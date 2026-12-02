#pragma once
#include <filesystem>
#include <vector>
#include <cstdint>

std::vector<std::filesystem::path> ChooseImages(void* window);
bool DecodeSystemImage(const std::filesystem::path& path,int& width,int& height,std::vector<std::uint8_t>& rgba);
