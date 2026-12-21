//
//  Created by ktiays on 2026/9/25.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#include "UiUi/Text/AttributedString/AttributedString.h"

namespace uiui {
AttributedString::AttributedString(std::string text, TextAttributes attributes) {
    runs_.push_back({std::move(text), std::move(attributes)});
}

void AttributedString::append(std::string_view text, const TextAttributes &attributes) {
    if (!runs_.empty() && runs_.back().attributes == attributes) {
        runs_.back().text.append(text);
        return;
    }
    runs_.push_back({std::string(text), attributes});
}

bool AttributedString::empty() const {
    for (const auto &run : runs_) {
        if (!run.text.empty()) {
            return false;
        }
    }
    return true;
}

std::string AttributedString::string() const {
    std::string result;
    for (const auto &run : runs_) {
        result += run.text;
    }
    return result;
}

bool AttributedString::operator==(const AttributedString &other) const {
    if (runs_.size() != other.runs_.size()) {
        return false;
    }
    for (size_t index = 0; index < runs_.size(); ++index) {
        if (runs_[index].text != other.runs_[index].text ||
            !(runs_[index].attributes == other.runs_[index].attributes)) {
            return false;
        }
    }
    return true;
}
} // namespace uiui
