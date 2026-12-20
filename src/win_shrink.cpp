#ifdef _WIN32
#define NOMINMAX
#include "pishrink_core.hpp"
#include "internal.hpp"
#include <windows.h>
#include <urlmon.h>
#include <array>
#include <filesystem>
#include <stdexcept>
#include <string>
#include <vector>

namespace pishrink {
namespace {
std::string quoteWin(const std::filesystem::path& path){auto s=path.string();std::string out="\"";for(char c:s){if(c=='\"')out+='\\';out+=c;}out+='\"';return out;}
struct ProcResult{DWORD code{};std::string output;};
ProcResult runProcess(const std::string& commandLine,const LogCallback& log){
    SECURITY_ATTRIBUTES sa{sizeof(sa),nullptr,TRUE};HANDLE readPipe=nullptr,writePipe=nullptr;if(!CreatePipe(&readPipe,&writePipe,&sa,0))throw std::runtime_error("CreatePipe failed");SetHandleInformation(readPipe,HANDLE_FLAG_INHERIT,0);
    STARTUPINFOA si{};si.cb=sizeof(si);si.dwFlags=STARTF_USESTDHANDLES|STARTF_USESHOWWINDOW;si.wShowWindow=SW_HIDE;si.hStdOutput=writePipe;si.hStdError=writePipe;si.hStdInput=GetStdHandle(STD_INPUT_HANDLE);PROCESS_INFORMATION pi{};
    std::vector<char> cmd(commandLine.begin(),commandLine.end());cmd.push_back('\0');BOOL ok=CreateProcessA(nullptr,cmd.data(),nullptr,nullptr,TRUE,CREATE_NO_WINDOW,nullptr,nullptr,&si,&pi);CloseHandle(writePipe);if(!ok){CloseHandle(readPipe);throw std::runtime_error("Unable to start filesystem tool");}
    std::string output;std::array<char,4096> buffer{};DWORD got=0;while(ReadFile(readPipe,buffer.data(),static_cast<DWORD>(buffer.size()),&got,nullptr)&&got){output.append(buffer.data(),got);if(log)log(std::string(buffer.data(),got));}
    WaitForSingleObject(pi.hProcess,INFINITE);DWORD code=0;GetExitCodeProcess(pi.hProcess,&code);CloseHandle(readPipe);CloseHandle(pi.hThread);CloseHandle(pi.hProcess);return {code,output};
}
std::filesystem::path findUnder(const std::filesystem::path& root,const std::string& name){std::error_code ec;for(std::filesystem::recursive_directory_iterator it(root,ec),end;it!=end&&!ec;it.increment(ec))if(it->is_regular_file(ec)&&it->path().filename().string()==name)return it->path();return {};}
void ensureBackend(const std::filesystem::path& toolDirectory,const LogCallback& log){
    const auto e2fsck=toolDirectory/"e2fsck.exe",resize2fs=toolDirectory/"resize2fs.exe";if(std::filesystem::exists(e2fsck)&&std::filesystem::exists(resize2fs))return;
    if(log){log("Windows ext4 backend is not installed.\n");log("Downloading the official Cygwin installer and e2fsprogs package...\n");}
    std::filesystem::create_directories(toolDirectory);const auto base=toolDirectory.parent_path(),cygroot=base/"cygroot",setup=base/"setup-x86_64.exe";std::filesystem::create_directories(cygroot);
    if(URLDownloadToFileA(nullptr,"https://cygwin.com/setup-x86_64.exe",setup.string().c_str(),0,nullptr)!=S_OK)throw std::runtime_error("Failed to download the official Cygwin installer. Check internet/proxy access.");
    auto install=runProcess(quoteWin(setup)+" -q -B -n -N -d -R "+quoteWin(cygroot)+" -s https://mirrors.kernel.org/sourceware/cygwin/ -P e2fsprogs",log);if(install.code!=0)throw std::runtime_error("Cygwin e2fsprogs backend installation failed");
    const auto sourceE2=findUnder(cygroot,"e2fsck.exe"),sourceResize=findUnder(cygroot,"resize2fs.exe");if(sourceE2.empty()||sourceResize.empty())throw std::runtime_error("Installed backend is incomplete");
    std::filesystem::copy_file(sourceE2,e2fsck,std::filesystem::copy_options::overwrite_existing);std::filesystem::copy_file(sourceResize,resize2fs,std::filesystem::copy_options::overwrite_existing);
    const auto bin=cygroot/"bin";std::error_code ec;if(std::filesystem::exists(bin))for(const auto& entry:std::filesystem::directory_iterator(bin,ec)){if(ec)break;const auto name=entry.path().filename().string();if(entry.is_regular_file()&&name.size()>7&&name.rfind("cyg",0)==0&&entry.path().extension()==".dll"){std::filesystem::copy_file(entry.path(),toolDirectory/entry.path().filename(),std::filesystem::copy_options::overwrite_existing,ec);ec.clear();}}
    if(!std::filesystem::exists(toolDirectory/"cygwin1.dll"))throw std::runtime_error("Cygwin runtime DLL was not installed");if(log)log("Filesystem backend installed locally. No WSL or VM was used.\n");
}
std::uint64_t parseMinimumBlocks(const std::string& text){const std::string needle="minimum size of the filesystem:";auto pos=text.find(needle);if(pos==std::string::npos)throw std::runtime_error("resize2fs did not report a minimum filesystem size");pos+=needle.size();while(pos<text.size()&&(text[pos]==' '||text[pos]=='\t'))++pos;std::uint64_t value=0;bool any=false;while(pos<text.size()&&text[pos]>='0'&&text[pos]<='9'){any=true;value=value*10+static_cast<unsigned>(text[pos++]-'0');}if(!any||value==0)throw std::runtime_error("Invalid minimum block count returned by resize2fs");return value;}
} // namespace

void ShrinkImage(const ShrinkOptions& options,const LogCallback& log){
    using detail::kSector;
    if(options.input.empty()||options.output.empty())throw std::runtime_error("Input and output are required");if(!std::filesystem::exists(options.input))throw std::runtime_error("Input image does not exist");
    if(std::filesystem::absolute(options.input).lexically_normal()==std::filesystem::absolute(options.output).lexically_normal())throw std::runtime_error("In-place shrinking is disabled for safety");
    if(std::filesystem::exists(options.output)&&!options.overwrite)throw std::runtime_error("Output already exists");
    ensureBackend(options.toolDirectory,log);const auto e2fsck=options.toolDirectory/"e2fsck.exe",resize2fs=options.toolDirectory/"resize2fs.exe";
    auto info=InspectImage(options.input);const auto& root=info.partitions.at(info.rootPartition);
    if(log){log("Partition table: "+std::string(info.style==PartitionStyle::Gpt?"GPT":"MBR")+"\n");log("Image: "+HumanBytes(info.fileSize)+"\n");log("Root ext filesystem: "+HumanBytes(info.rootFs.sizeBytes)+"\n");log("Creating safe output copy...\n");}
    CopyFileBuffered(options.input,options.output,log);auto tmpDir=std::filesystem::temp_directory_path()/("PishrinkNative-"+std::to_string(GetCurrentProcessId()));std::filesystem::create_directories(tmpDir);auto rootFile=tmpDir/"rootfs.ext4";
    try{
        if(log)log("Extracting ext root partition...\n");ExtractRange(options.output,rootFile,root.startLba*kSector,root.sectors*kSector);
        auto check=runProcess(quoteWin(e2fsck)+" -pf "+quoteWin(rootFile),log);if(check.code>=4){if(log)log("Filesystem needs repair; running e2fsck -fy...\n");check=runProcess(quoteWin(e2fsck)+" -fy "+quoteWin(rootFile),log);if(check.code>=4)throw std::runtime_error("e2fsck could not repair the filesystem");}
        auto estimate=runProcess(quoteWin(resize2fs)+" -P "+quoteWin(rootFile),log);if(estimate.code!=0)throw std::runtime_error("resize2fs -P failed");std::uint64_t minBlocks=parseMinimumBlocks(estimate.output);const auto currentBlocks=info.rootFs.blocks;
        bool resized=false;
        if(minBlocks<currentBlocks){
            const auto freeBlocks=currentBlocks-minBlocks;for(std::uint64_t extra:{5000ull,1000ull,100ull})if(freeBlocks>extra){minBlocks+=extra;break;}
            if(log)log("Shrinking ext filesystem to "+std::to_string(minBlocks)+" blocks...\n");auto resize=runProcess(quoteWin(resize2fs)+" -p "+quoteWin(rootFile)+" "+std::to_string(minBlocks),log);if(resize.code!=0)throw std::runtime_error("resize2fs failed");
            check=runProcess(quoteWin(e2fsck)+" -pf "+quoteWin(rootFile),log);if(check.code>=4)throw std::runtime_error("Post-resize filesystem verification failed");
            resized=true;
        }else{
            minBlocks=currentBlocks;if(log)log("Filesystem is already at minimum size; trimming partition slack only.\n");
        }
        const std::uint64_t fsBytes=minBlocks*static_cast<std::uint64_t>(info.rootFs.blockSize),newSectors=(fsBytes+kSector-1)/kSector;if(resized){if(log)log("Writing resized filesystem back to image...\n");InjectRange(rootFile,options.output,root.startLba*kSector,fsBytes);}
        std::uint64_t newImageBytes=0;ResizePartitionTable(options.output,info,newSectors,newImageBytes);if(log)log("New image size: "+HumanBytes(newImageBytes)+"\n");
        auto verify=InspectImage(options.output);if(verify.rootFs.blocks!=minBlocks)throw std::runtime_error("Final image verification detected an unexpected filesystem size");const auto& verifyRoot=verify.partitions.at(verify.rootPartition);auto finalRoot=tmpDir/"final-rootfs.ext4";ExtractRange(options.output,finalRoot,verifyRoot.startLba*kSector,verifyRoot.sectors*kSector);check=runProcess(quoteWin(e2fsck)+" -pf "+quoteWin(finalRoot),log);std::filesystem::remove(finalRoot);if(check.code>=4)throw std::runtime_error("Final on-image filesystem verification failed");if(log)log("Verification passed.\n");
        if(!options.keepTemporary){std::filesystem::remove(rootFile);std::filesystem::remove(tmpDir);}
    }catch(...){if(!options.keepTemporary){std::error_code ec;std::filesystem::remove(rootFile,ec);std::filesystem::remove(tmpDir,ec);}std::error_code ec;std::filesystem::remove(options.output,ec);throw;}
}
} // namespace pishrink
#endif
