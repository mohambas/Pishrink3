#include "pishrink_core.hpp"
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <string>

int main(int argc, char** argv) {
    try {
        if (argc < 3) {
            std::cout << "PishrinkNative CLI\n"
                      << "  inspect <image.img>\n"
#ifdef _WIN32
                      << "  shrink <input.img> <output.img> [tools-dir]\n"
#endif
                      ;
            return 2;
        }
        const std::string cmd = argv[1];
        if (cmd == "inspect") {
            auto info = pishrink::InspectImage(argv[2]);
            std::cout << "style=" << (info.style == pishrink::PartitionStyle::Gpt ? "GPT" : "MBR") << "\n";
            std::cout << "image_bytes=" << info.fileSize << "\n";
            std::cout << "partitions=" << info.partitions.size() << "\n";
            const auto& p = info.partitions.at(info.rootPartition);
            std::cout << "root_index=" << p.index << "\n";
            std::cout << "root_start_lba=" << p.startLba << "\n";
            std::cout << "root_sectors=" << p.sectors << "\n";
            std::cout << "ext_blocks=" << info.rootFs.blocks << "\n";
            std::cout << "ext_block_size=" << info.rootFs.blockSize << "\n";
            return 0;
        }
#ifdef _WIN32
        if (cmd == "shrink") {
            if (argc < 4) throw std::runtime_error("shrink requires input and output");
            std::filesystem::path tools = argc >= 5 ? argv[4] : pishrink::DefaultBackendDirectory();
            pishrink::ShrinkOptions options{argv[2], argv[3], tools, true, false};
            pishrink::ShrinkImage(options, [](const std::string& s) { std::cout << s << std::flush; });
            return 0;
        }
#endif
        throw std::runtime_error("Unknown command");
    } catch (const std::exception& e) {
        std::cerr << "ERROR: " << e.what() << "\n";
        return 1;
    }
}
