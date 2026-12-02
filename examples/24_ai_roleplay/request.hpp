#pragma once

#include <optional>
#include <string>
#include <string_view>

namespace airp {

enum class Provider { google, groq, openRouter };

std::string_view trimmed(std::string_view value);
std::optional<std::string> generate(Provider provider, std::string_view token, std::string_view model,
    std::string_view userPrompt, std::string_view systemPrompt);

}
