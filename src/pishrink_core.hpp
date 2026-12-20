#pragma once

#include <cstdint>
#include <filesystem>
#include <functional>
#include <string>
#include <vector>

namespace pishrink {

enum class PartitionStyle { Mbr, Gpt };

struct Partition {
    std::uint32_t index{};
    std::uint64_t startLba{};
    std::uint64_t sectors{};
    std::uint8_t mbrType{};
    bool ext4{};
};

struct Ext4Info {
    std::uint64_t blocks{};
    std::uint32_t blockSize{};
    std::uint64_t sizeBytes{};
};

struct ImageInfo {
    PartitionStyle style{PartitionStyle::Mbr};
    std::uint64_t fileSize{};
    std::uint32_t sectorSize{512};
    std::vector<Partition> partitions;
    std::size_t rootPartition{};
    Ext4Info rootFs;
};

struct ShrinkOptions {
    std::filesystem::path input;
    std::filesystem::path output;
    std::filesystem::path toolDirectory;
    bool overwrite{false};
    bool keepTemporary{false};
};

using LogCallback = std::function<void(const std::string&)>;

ImageInfo InspectImage(const std::filesystem::path& image);
void ResizePartitionTable(const std::filesystem::path& image, const ImageInfo& info,
                          std::uint64_t newRootSectors, std::uint64_t& newImageBytes);
void ExtractRange(const std::filesystem::path& source, const std::filesystem::path& destination,
                  std::uint64_t offset, std::uint64_t bytes);
void InjectRange(const std::filesystem::path& source, const std::filesystem::path& destination,
                 std::uint64_t offset, std::uint64_t bytes);
void CopyFileBuffered(const std::filesystem::path& source, const std::filesystem::path& destination,
                      const LogCallback& log = {});
std::string HumanBytes(std::uint64_t bytes);
std::filesystem::path DefaultBackendDirectory();

#ifdef _WIN32
void ShrinkImage(const ShrinkOptions& options, const LogCallback& log);
#endif

} // namespace pishrink
