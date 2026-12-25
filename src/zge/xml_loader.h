#pragma once
// Loaders for the elements of an XML file. A loader knows what to do with an element, a list of loaders finds the one for a tag.
#include "zge/containers.h"
#include "zge/xml.h"

namespace xmn::zge {
struct XmlLoader {                                      // "XMLLoader"; the table belongs to the original
    enum Slot : uint32_t { ReadElement = 1 };
    addr table;
    // All elements at this level: ReadElement for each one. into: those inside the open element. false: one of them did not work.
    bool read_all(XmlDocument*, void* target, uint32_t, bool into, uint32_t);
};
struct XmlScope { addr table; uint32_t tag; Link link; uint32_t flags; }; // flags 1: is in a list
static_assert(sizeof(XmlScope) == 0x14);
struct XmlScopes : XmlLoader {                          // "zXMLLoader"
    Link scopes;                                        // a ring

    void add(XmlScope*);
    XmlScope* find(uint32_t tag);
    bool read(XmlDocument*, void* target, uint32_t tag, uint32_t, bool lenient); // true for unknown tags
};
void remove(XmlScope*);
} // namespace xmn::zge
