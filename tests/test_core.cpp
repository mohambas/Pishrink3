#include "pishrink_core.hpp"
#include <array>
#include <cassert>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <vector>

namespace fs = std::filesystem;

static void put32(unsigned char* p, std::uint32_t v){p[0]=v;p[1]=v>>8;p[2]=v>>16;p[3]=v>>24;}
static void put64(unsigned char* p, std::uint64_t v){put32(p,(std::uint32_t)v);put32(p+4,(std::uint32_t)(v>>32));}
static std::uint32_t crc32(const unsigned char* data,std::size_t size){std::uint32_t c=0xffffffffu;for(std::size_t i=0;i<size;i++){c^=data[i];for(int b=0;b<8;b++)c=(c>>1)^(0xedb88320u&(0u-(c&1u)));}return ~c;}
static void writeExt(std::fstream& io,std::uint64_t start,std::uint64_t blocks=4096,std::uint32_t log=2){std::array<unsigned char,1024> sb{};put32(sb.data()+4,(std::uint32_t)blocks);put32(sb.data()+0x18,log);sb[0x38]=0x53;sb[0x39]=0xef;io.seekp(start+1024);io.write((char*)sb.data(),sb.size());}

static fs::path makeMbr(){auto p=fs::temp_directory_path()/"pishrink-test-mbr.img";std::fstream io(p,std::ios::binary|std::ios::out|std::ios::trunc);io.seekp(32*1024*1024-1);io.put(0);std::array<unsigned char,512> m{};m[510]=0x55;m[511]=0xaa;auto* e1=m.data()+446;e1[4]=0x0c;put32(e1+8,2048);put32(e1+12,8192);auto* e2=m.data()+462;e2[4]=0x83;put32(e2+8,12288);put32(e2+12,32768);io.seekp(0);io.write((char*)m.data(),512);writeExt(io,12288ull*512,2048);io.close();return p;}

static fs::path makeGpt(){auto p=fs::temp_directory_path()/"pishrink-test-gpt.img";const std::uint64_t sectors=131072;std::fstream io(p,std::ios::binary|std::ios::out|std::ios::trunc);io.seekp(sectors*512-1);io.put(0);
 std::array<unsigned char,512> m{};m[510]=0x55;m[511]=0xaa;auto* pe=m.data()+446;pe[4]=0xee;put32(pe+8,1);put32(pe+12,(std::uint32_t)(sectors-1));io.seekp(0);io.write((char*)m.data(),512);
 const std::uint32_t n=128, es=128;std::vector<unsigned char> entries(n*es);unsigned char type[16]={0xaf,0x3d,0xc6,0x0f,0x83,0x84,0x72,0x47,0x8e,0x79,0x3d,0x69,0xd8,0x47,0x7d,0xe4};std::memcpy(entries.data(),type,16);put64(entries.data()+32,2048);put64(entries.data()+40,4095);std::memcpy(entries.data()+es,type,16);put64(entries.data()+es+32,8192);put64(entries.data()+es+40,65535);auto ec=crc32(entries.data(),entries.size());io.seekp(2*512);io.write((char*)entries.data(),entries.size());
 std::array<unsigned char,512> h{};std::memcpy(h.data(),"EFI PART",8);put32(h.data()+8,0x00010000);put32(h.data()+12,92);put64(h.data()+24,1);put64(h.data()+32,sectors-1);put64(h.data()+40,34);put64(h.data()+48,sectors-34);put64(h.data()+72,2);put32(h.data()+80,n);put32(h.data()+84,es);put32(h.data()+88,ec);put32(h.data()+16,crc32(h.data(),92));io.seekp(512);io.write((char*)h.data(),512);
 writeExt(io,8192ull*512,2048);io.close();return p;}

int main(){
 auto m=makeMbr(); auto mi=pishrink::InspectImage(m); assert(mi.style==pishrink::PartitionStyle::Mbr);assert(mi.partitions.size()==2);assert(mi.partitions[mi.rootPartition].index==2);assert(mi.rootFs.blockSize==4096);assert(mi.rootFs.blocks==2048);std::uint64_t out=0;pishrink::ResizePartitionTable(m,mi,16384,out);assert(out==(12288ull+16384)*512);auto mi2=pishrink::InspectImage(m);assert(mi2.partitions[mi2.rootPartition].sectors==16384);fs::remove(m);
 auto g=makeGpt();auto gi=pishrink::InspectImage(g);assert(gi.style==pishrink::PartitionStyle::Gpt);assert(gi.partitions.size()==2);assert(gi.partitions[gi.rootPartition].index==2);std::uint64_t gout=0;pishrink::ResizePartitionTable(g,gi,20000,gout);auto gi2=pishrink::InspectImage(g);assert(gi2.partitions[gi2.rootPartition].sectors==20000);assert(gout<131072ull*512);fs::remove(g);
 std::cout<<"All core tests passed\n";return 0;
}
