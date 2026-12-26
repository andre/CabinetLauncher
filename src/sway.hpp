#pragma once

#include <string>
#include <vector>

// True if sway has a window with every one of these titles. False if sway
// cannot be asked.
bool swayHasWindows(const std::vector<std::string>& titles);
