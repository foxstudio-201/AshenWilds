#pragma once
#include <string>

bool UiCodepoint(int code);
bool AppendUiCharacter(std::string& text,int code,int limit);
std::string NormalizeUiText(const std::string& text);
