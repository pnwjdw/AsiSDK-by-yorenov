#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace taxi {

std::string stripColorTags(std::string_view text);
std::optional<std::vector<std::string>> parseOrders(std::string_view message, int maxDistance);

}
