#include "pishrink_core.hpp"
#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <stdexcept>
#include <vector>

namespace pishrink {
void ExtractRange(const std::filesystem::path& source,const std::filesystem::path& destination,std::uint64_t offset,std::uint64_t bytes){
    std::ifstream in(source,std::ios::binary); std::ofstream out(destination,std::ios::binary|std::ios::trunc);
    if(!in||!out)throw std::runtime_error("Unable to open file for extraction");
    in.seekg(static_cast<std::streamoff>(offset));
    std::vector<char> buffer(8*1024*1024); while(bytes){const auto chunk=static_cast<std::size_t>(std::min<std::uint64_t>(bytes,buffer.size()));if(!in.read(buffer.data(),static_cast<std::streamsize>(chunk)))throw std::runtime_error("Read failed during extraction");out.write(buffer.data(),static_cast<std::streamsize>(chunk));if(!out)throw std::runtime_error("Write failed during extraction");bytes-=chunk;}
}
void InjectRange(const std::filesystem::path& source,const std::filesystem::path& destination,std::uint64_t offset,std::uint64_t bytes){
    std::ifstream in(source,std::ios::binary); std::fstream out(destination,std::ios::binary|std::ios::in|std::ios::out);
    if(!in||!out)throw std::runtime_error("Unable to open file for injection");
    out.seekp(static_cast<std::streamoff>(offset));
    std::vector<char> buffer(8*1024*1024); while(bytes){const auto chunk=static_cast<std::size_t>(std::min<std::uint64_t>(bytes,buffer.size()));if(!in.read(buffer.data(),static_cast<std::streamsize>(chunk)))throw std::runtime_error("Read failed during injection");out.write(buffer.data(),static_cast<std::streamsize>(chunk));if(!out)throw std::runtime_error("Write failed during injection");bytes-=chunk;}
}
void CopyFileBuffered(const std::filesystem::path& source,const std::filesystem::path& destination,const LogCallback& log){
    std::ifstream in(source,std::ios::binary); std::ofstream out(destination,std::ios::binary|std::ios::trunc); if(!in||!out)throw std::runtime_error("Unable to open input/output image");
    const auto total=std::filesystem::file_size(source); std::vector<char> buffer(16*1024*1024); std::uint64_t done=0; unsigned nextPct=10;
    while(in){in.read(buffer.data(),static_cast<std::streamsize>(buffer.size()));const auto n=in.gcount();if(n<=0)break;out.write(buffer.data(),n);if(!out)throw std::runtime_error("Copy failed");done+=static_cast<std::uint64_t>(n);const unsigned pct=total?static_cast<unsigned>(done*100/total):100;if(log&&pct>=nextPct){log("Copy: "+std::to_string(pct)+"%\n");nextPct+=10;}}
}
std::string HumanBytes(std::uint64_t bytes){static const char* units[]={"B","KiB","MiB","GiB","TiB"};double v=static_cast<double>(bytes);int u=0;while(v>=1024.0&&u<4){v/=1024.0;++u;}std::ostringstream os;os<<std::fixed<<std::setprecision(u?2:0)<<v<<' '<<units[u];return os.str();}
std::filesystem::path DefaultBackendDirectory(){
#ifdef _WIN32
    char* local=nullptr; std::size_t length=0;
    if(_dupenv_s(&local,&length,"LOCALAPPDATA")==0&&local){
        std::filesystem::path result=std::filesystem::path(local)/"PishrinkNative"/"backend";
        std::free(local); return result;
    }
    return std::filesystem::temp_directory_path()/"PishrinkNative"/"backend";
#else
    return {};
#endif
}
} // namespace pishrink
