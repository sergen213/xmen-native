#pragma once
// Documents and the texts of their attributes, both on the guest's stack.
#include "world/original.h"
#include "zge/original.h"
#include "zge/text.h"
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
// ---- readers of sounds: while they are open the loader of the game hands them the elements with their name
struct Scope {
    addr table;
    uint32_t name, unknown_08[2];
    uint8_t is_open, unknown_11[3];
    addr target, targets;
    uint32_t count, position;
};
class OpenScope {
    port::Temporary<Scope> scope_;
public:
    OpenScope(uint32_t name, addr table, void* target, bool lists = true) {
        scope_->table = original::kScopeTable;
        scope_->name = name;
        original::open_scope(original::xml_loader(), &*scope_);
        scope_->table = table;
        scope_->target = guest::to_guest(target);
        if (!lists) return;
        scope_->targets = guest::to_guest(&scope_->target);
        scope_->count = 1;
    }
    ~OpenScope() {
        scope_->table = original::kScopeTable;
        if (scope_->is_open & 1) original::close_scope(original::xml_loader(), &*scope_);
    }
};
inline void read_scopes(const Document& xml, const char* path) { port::virtual_call<void>(guest::ptr(original::xml_loader()), 3, xml.get(), path, 0, 1, 1); }
} // namespace xmn::world
