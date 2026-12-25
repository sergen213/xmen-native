#pragma once
// The text class of the engine: up to 63 characters are inside the object, longer texts on the heap.
#include "zge/callback.h"

namespace xmn::zge {
struct String {
    static constexpr uint32_t kLocal = 64;
    addr table;                                         // its only virtual function is the destructor
    Ptr<char> text;
    uint32_t capacity, length;                          // without the 0 at the end
    char local[kLocal];

    String* create(const char*);                        // 0 counts as ""
    String* create(const String&);
    void destroy();                                     // the text only
    String* assign(const String&);
    String* append(const String&);
    void push_back(char);
    int32_t find(uint32_t from, const char* what) const; // -1 if it is not there
private:
    void reserve(uint32_t length);                      // sets text and capacity, forgets what was there
};
static_assert(sizeof(String) == 0x50);

// These make a new object at `to` and return it.
String* part(String* to, String& of, uint32_t from, uint32_t until); // the two places may be exchanged
String* lower_case(String* to, const String& of);
String* trimmed(String* to, const String& of);          // without white space around it

// A String on the stack of the caller, for the time of a block.
class TemporaryString {
    port::Temporary<String> object_;
public:
    TemporaryString() = default;
    explicit TemporaryString(const char* text) { object_->create(text); }
    ~TemporaryString() { if (object_->table) object_->destroy(); }
    String& operator*() const { return *object_; }
    String* operator->() const { return &*object_; }
};
} // namespace xmn::zge
