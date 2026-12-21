//
//  Created by ktiays on 2026/9/25.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

#pragma once

#include <functional>
#include <memory>
#include <typeinfo>
#include <utility>

namespace uiui::detail::diffable {

// A type-erased section or item identifier, the counterpart of the AnyHashable values UIKit's Swift
// snapshot bridges into its Objective-C storage. The templated snapshot and data source convert
// their identifier types to and from this value, so the storage, the diff and the view updates are
// compiled once. Identifier types must be copyable, equality comparable and hashable with
// std::hash, and equal identifiers must hash equally.
class Identifier {
    public:
    Identifier() = default;

    template <class Value> static Identifier make(Value value) {
        Identifier identifier;
        const size_t hash = std::hash<Value>()(value);
        identifier.box_ = std::make_shared<const Box<Value>>(std::move(value));
        identifier.hash_ = hash;
        return identifier;
    }

    template <class Value> const Value &value() const {
        return static_cast<const Box<Value> &>(*box_).value_;
    }

    bool isValid() const {
        return box_ != nullptr;
    }

    size_t hash() const {
        return hash_;
    }

    bool operator==(const Identifier &other) const {
        if (box_ == other.box_) {
            return true;
        }
        return box_ && other.box_ && hash_ == other.hash_ && box_->equals(*other.box_);
    }

    private:
    struct BoxBase {
        virtual ~BoxBase() = default;

        virtual bool equals(const BoxBase &other) const = 0;

        virtual const std::type_info &type() const = 0;
    };

    template <class Value> struct Box final : BoxBase {
        explicit Box(Value value) : value_(std::move(value)) {}

        bool equals(const BoxBase &other) const override {
            return other.type() == typeid(Value) && static_cast<const Box &>(other).value_ == value_;
        }

        const std::type_info &type() const override {
            return typeid(Value);
        }

        Value value_;
    };

    std::shared_ptr<const BoxBase> box_;
    size_t hash_ = 0;
};

struct IdentifierHash {
    size_t operator()(const Identifier &identifier) const noexcept {
        return identifier.hash();
    }
};

} // namespace uiui::detail::diffable
