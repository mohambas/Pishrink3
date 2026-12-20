#include "pishrink_core.hpp"
#include "internal.hpp"
#include <algorithm>
#include <array>
#include <cstring>
#include <fstream>
#include <limits>
#include <stdexcept>
#include <vector>

namespace pishrink::detail {
Ext4Info ReadExt4(std::ifstream& in,std::uint64_t partitionStartBytes){
    auto sb=readAt(in,partitionStartBytes+1024,1024);
    if(le16(sb.data()+0x38)!=kExtMagic)return {};
    const auto logBlock=le32(sb.data()+0x18);
    if(logBlock>6)throw std::runtime_error("Unsupported ext block size");
    const std::uint32_t blockSize=1024u<<logBlock;
    const std::uint64_t blocks=static_cast<std::uint64_t>(le32(sb.data()+0x04))|(static_cast<std::uint64_t>(le32(sb.data()+0x150))<<32);
    if(blocks==0)throw std::runtime_error("Invalid ext filesystem block count");
    if(blocks>std::numeric_limits<std::uint64_t>::max()/blockSize)throw std::runtime_error("Filesystem size overflow");
    return {blocks,blockSize,blocks*blockSize};
}
} // namespace pishrink::detail

namespace pishrink {
using namespace detail;

ImageInfo InspectImage(const std::filesystem::path& image){
    std::ifstream in(image,std::ios::binary);
    if(!in)throw std::runtime_error("Unable to open image");
    const auto fileSize=std::filesystem::file_size(image);
    if(fileSize<4096)throw std::runtime_error("Image is too small");
    auto mbr=readAt(in,0,512);
    if(mbr[510]!=0x55||mbr[511]!=0xAA)throw std::runtime_error("Missing MBR/GPT signature");
    bool protective=false;
    for(int i=0;i<4;++i)if(mbr[446+i*16+4]==0xEE)protective=true;

    ImageInfo info; info.fileSize=fileSize;
    if(!protective){
        info.style=PartitionStyle::Mbr;
        for(int i=0;i<4;++i){
            const auto* e=mbr.data()+446+i*16;
            const auto type=e[4];
            const std::uint64_t start=le32(e+8),sectors=le32(e+12);
            if(!type||!sectors)continue;
            if(type==0x05||type==0x0F||type==0x85)throw std::runtime_error("Extended/logical MBR partitions are not supported in this build");
            if((start+sectors)*kSector>fileSize)throw std::runtime_error("Partition extends beyond image size");
            auto ext=ReadExt4(in,start*kSector);
            info.partitions.push_back({static_cast<std::uint32_t>(i+1),start,sectors,type,ext.blocks!=0});
        }
    }else{
        info.style=PartitionStyle::Gpt;
        auto hdr=readAt(in,512,512);
        if(std::memcmp(hdr.data(),"EFI PART",8)!=0)throw std::runtime_error("Protective MBR found but GPT header is missing");
        const auto headerSize=le32(hdr.data()+12);
        if(headerSize<92||headerSize>512)throw std::runtime_error("Invalid GPT header size");
        const auto entriesLba=le64(hdr.data()+72);
        const auto entryCount=le32(hdr.data()+80),entrySize=le32(hdr.data()+84);
        if(entrySize<128||entrySize>4096||entryCount>4096)throw std::runtime_error("Unsupported GPT partition array");
        std::vector<unsigned char> ebuf(entrySize);
        for(std::uint32_t i=0;i<entryCount;++i){
            const auto off=entriesLba*kSector+static_cast<std::uint64_t>(i)*entrySize;
            if(off+entrySize>fileSize)throw std::runtime_error("GPT entries exceed image size");
            in.seekg(static_cast<std::streamoff>(off));
            if(!in.read(reinterpret_cast<char*>(ebuf.data()),entrySize))throw std::runtime_error("GPT read failed");
            if(guidIsZero(ebuf.data()))continue;
            const auto first=le64(ebuf.data()+32),last=le64(ebuf.data()+40);
            if(last<first||(last+1)*kSector>fileSize)throw std::runtime_error("Invalid GPT partition range");
            auto ext=ReadExt4(in,first*kSector);
            info.partitions.push_back({i+1,first,last-first+1,0,ext.blocks!=0});
        }
    }
    if(info.partitions.empty())throw std::runtime_error("No partitions found");
    std::size_t root=static_cast<std::size_t>(-1); std::uint64_t furthestEnd=0;
    for(std::size_t i=0;i<info.partitions.size();++i){
        const auto end=info.partitions[i].startLba+info.partitions[i].sectors;
        furthestEnd=std::max(furthestEnd,end);
        if(info.partitions[i].ext4&&(root==static_cast<std::size_t>(-1)||info.partitions[i].startLba>info.partitions[root].startLba))root=i;
    }
    if(root==static_cast<std::size_t>(-1))throw std::runtime_error("No ext2/3/4 filesystem partition found");
    const auto& rp=info.partitions[root];
    if(rp.startLba+rp.sectors!=furthestEnd)throw std::runtime_error("The ext root partition is not the last partition; refusing unsafe shrink");
    info.rootPartition=root;
    info.rootFs=ReadExt4(in,rp.startLba*kSector);
    if(info.rootFs.sizeBytes>rp.sectors*kSector)throw std::runtime_error("Filesystem is larger than its partition");
    return info;
}

void ResizePartitionTable(const std::filesystem::path& image,const ImageInfo& info,std::uint64_t newRootSectors,std::uint64_t& newImageBytes){
    if(!newRootSectors)throw std::runtime_error("Invalid target partition size");
    const auto& root=info.partitions.at(info.rootPartition);
    if(newRootSectors>root.sectors)throw std::runtime_error("Target partition size exceeds original");
    std::fstream io(image,std::ios::binary|std::ios::in|std::ios::out);
    if(!io)throw std::runtime_error("Unable to update partition table");
    if(info.style==PartitionStyle::Mbr){
        std::array<unsigned char,512> mbr{}; io.seekg(0); io.read(reinterpret_cast<char*>(mbr.data()),512);
        auto* e=mbr.data()+446+(root.index-1)*16; put32(e+12,static_cast<std::uint32_t>(newRootSectors));
        io.seekp(0); io.write(reinterpret_cast<const char*>(mbr.data()),512); io.flush();
        newImageBytes=(root.startLba+newRootSectors)*kSector; io.close(); std::filesystem::resize_file(image,newImageBytes); return;
    }
    std::array<unsigned char,512> hdr{}; io.seekg(512); io.read(reinterpret_cast<char*>(hdr.data()),512);
    if(std::memcmp(hdr.data(),"EFI PART",8)!=0)throw std::runtime_error("GPT header missing during update");
    const auto headerSize=le32(hdr.data()+12);
    const auto entriesLba=le64(hdr.data()+72);
    const auto entryCount=le32(hdr.data()+80),entrySize=le32(hdr.data()+84);
    const std::uint64_t entriesBytes=static_cast<std::uint64_t>(entryCount)*entrySize;
    const std::uint64_t entriesSectors=(entriesBytes+kSector-1)/kSector;
    std::vector<unsigned char> entries(static_cast<std::size_t>(entriesSectors*kSector),0);
    io.seekg(static_cast<std::streamoff>(entriesLba*kSector)); io.read(reinterpret_cast<char*>(entries.data()),static_cast<std::streamsize>(entries.size()));
    if(!io)throw std::runtime_error("Failed to read GPT entries");
    const std::uint64_t targetLast=root.startLba+newRootSectors-1;
    auto* target=entries.data()+static_cast<std::uint64_t>(root.index-1)*entrySize; put64(target+40,targetLast);
    const auto entriesCrc=crc32(entries.data(),static_cast<std::size_t>(entriesBytes));
    const std::uint64_t minDiskSectors=targetLast+1+entriesSectors+1;
    const std::uint64_t newDiskSectors=alignUp(minDiskSectors,2048),backupHeaderLba=newDiskSectors-1,backupEntriesLba=backupHeaderLba-entriesSectors,lastUsable=backupEntriesLba-1;
    if(targetLast>lastUsable)throw std::runtime_error("GPT target overlaps backup table");
    newImageBytes=newDiskSectors*kSector; io.close(); std::filesystem::resize_file(image,newImageBytes); io.open(image,std::ios::binary|std::ios::in|std::ios::out);
    io.seekp(static_cast<std::streamoff>(entriesLba*kSector)); io.write(reinterpret_cast<const char*>(entries.data()),static_cast<std::streamsize>(entries.size()));
    put64(hdr.data()+32,backupHeaderLba); put64(hdr.data()+48,lastUsable); put32(hdr.data()+88,entriesCrc); put32(hdr.data()+16,0); put32(hdr.data()+16,crc32(hdr.data(),headerSize));
    io.seekp(512); io.write(reinterpret_cast<const char*>(hdr.data()),512);
    io.seekp(static_cast<std::streamoff>(backupEntriesLba*kSector)); io.write(reinterpret_cast<const char*>(entries.data()),static_cast<std::streamsize>(entries.size()));
    auto backup=hdr; put64(backup.data()+24,backupHeaderLba); put64(backup.data()+32,1); put64(backup.data()+72,backupEntriesLba); put32(backup.data()+16,0); put32(backup.data()+16,crc32(backup.data(),headerSize));
    io.seekp(static_cast<std::streamoff>(backupHeaderLba*kSector)); io.write(reinterpret_cast<const char*>(backup.data()),512);
    std::array<unsigned char,512> mbr{}; io.seekg(0); io.read(reinterpret_cast<char*>(mbr.data()),512); auto* pe=mbr.data()+446;
    put32(pe+12,static_cast<std::uint32_t>(std::min<std::uint64_t>(newDiskSectors-1,0xFFFFFFFFull))); io.seekp(0); io.write(reinterpret_cast<const char*>(mbr.data()),512); io.flush();
}
} // namespace pishrink
