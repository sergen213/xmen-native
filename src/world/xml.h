#pragma once
// Documents and the texts of their attributes, both on the guest's stack.
#include "world/base.h"
#include "zge/original.h"
#include "zge/xml.h"

namespace xmn::world {
class Document {
    port::Temporary<zge::XmlDocument> xml_;
public:
    Document() { xml_->create(); }
    ~Document() { xml_->destroy(); }
    zge::XmlDocument* operator->() const { return &*xml_; }
    zge::XmlDocument* get() const { return &*xml_; }
    operator zge::XmlDocument*() const { return &*xml_; }
};
// Text of an attribute, without the white space around it.
class Value {
    zge::TemporaryString text_;
public:
    Value(const zge::XmlDocument* xml, const char* name) {
        zge::TemporaryString whole;
        xml->attribute(&*whole, name);
        zge::trimmed(&*text_, *whole);
    }
    explicit operator bool() const { return text_->length >= 1; }
    const char* text() const { return text_->text.get(); }
    uint32_t hash() const { return zge::name_hash(0, text()); }
    int scan(float* to) const { return zge::original::c_sscanf(text(), guest::ptr<const char>(zge::original::kFloatFormat), to); }
    int scan(int32_t* to) const { return zge::original::c_sscanf(text(), guest::ptr<const char>(zge::original::kIntegerFormat), to); }
    bool flag() const {
        port::Temporary<int32_t> number;                   // 0 if the text is no number
        scan(&*number);
        return *number != 0;
    }
};
} // namespace xmn::world
