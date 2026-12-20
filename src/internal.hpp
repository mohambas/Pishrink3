#pragma once
#include "pishrink_core.hpp"
#include <array>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <limits>
#include <stdexcept>
#include <vector>

namespace pishrink::detail {
constexpr std::uint64_t kSector = 512;
constexpr std::uint16_t kExtMagic = 0xEF53;
inline std::uint16_t le16(const unsigned char* p){return static_cast<std::uint16_t>(p[0])|(static_cast<std::uint16_t>(p[1])<<8);}
inline std::uint32_t le32(const unsigned char* p){return static_cast<std::uint32_t>(p[0])|(static_cast<std::uint32_t>(p[1])<<8)|(static_cast<std::uint32_t>(p[2])<<16)|(static_cast<std::uint32_t>(p[3])<<24);}
inline std::uint64_t le64(const unsigned char* p){return static_cast<std::uint64_t>(le32(p))|(static_cast<std::uint64_t>(le32(p+4))<<32);}
inline void put32(unsigned char* p,std::uint32_t v){p[0]=static_cast<unsigned char>(v);p[1]=static_cast<unsigned char>(v>>8);p[2]=static_cast<unsigned char>(v>>16);p[3]=static_cast<unsigned char>(v>>24);}
inline void put64(unsigned char* p,std::uint64_t v){put32(p,static_cast<std::uint32_t>(v));put32(p+4,static_cast<std::uint32_t>(v>>32));}
inline std::uint32_t crc32(const unsigned char* data,std::size_t size){std::uint32_t crc=0xFFFFFFFFu;for(std::size_t i=0;i<size;++i){crc^=data[i];for(int b=0;b<8;++b)crc=(crc>>1)^(0xEDB88320u&(0u-(crc&1u)));}return ~crc;}
inline std::vector<unsigned char> readAt(std::ifstream& in,std::uint64_t offset,std::size_t size){std::vector<unsigned char> data(size);in.seekg(static_cast<std::streamoff>(offset));if(!in.read(reinterpret_cast<char*>(data.data()),static_cast<std::streamsize>(size)))throw std::runtime_error("Unexpected end of image while reading metadata");return data;}
inline bool guidIsZero(const unsigned char* p){for(int i=0;i<16;++i)if(p[i]!=0)return false;return true;}
inline std::uint64_t alignUp(std::uint64_t n,std::uint64_t a){return ((n+a-1)/a)*a;}
Ext4Info ReadExt4(std::ifstream& in,std::uint64_t partitionStartBytes);
} // namespace pishrink::detail
