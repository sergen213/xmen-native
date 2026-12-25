#include "zge/xml_loader.h"

namespace xmn::zge {
namespace { XmlScope* scope_of(Link* l) { return reinterpret_cast<XmlScope*>(reinterpret_cast<char*>(l) - offsetof(XmlScope, link)); } }
bool XmlLoader::read_all(XmlDocument* xml, void* target, uint32_t a, bool into, uint32_t b) {
    const bool inside = into && xml->into();
    if (into && !inside) return true;
    bool good = true, more;
    do {
        if (const uint32_t tag = xml->hashed_name()) good &= port::virtual_call<bool>(this, ReadElement, xml, target, tag, a, b);
        more = xml->next(nullptr);
    } while (more && good);
    if (inside) good &= xml->out_of();
    return good;
}
void XmlScopes::add(XmlScope* s) {
    s->link.previous = ptr_to(&scopes);
    s->link.next = scopes.next;
    scopes.next->previous = ptr_to(&s->link);
    scopes.next = ptr_to(&s->link);
    s->flags |= 1;
}
XmlScope* XmlScopes::find(uint32_t tag) {
    for (Link* l = scopes.next.get(); l != &scopes; l = l->next.get()) if (scope_of(l)->tag == tag) return scope_of(l);
    return nullptr;
}
bool XmlScopes::read(XmlDocument* xml, void* target, uint32_t tag, uint32_t a, bool lenient) {
    XmlScope* const s = find(tag);
    return !s || port::virtual_call<bool>(s, XmlLoader::ReadElement, xml, target, a) || lenient;
}
void remove(XmlScope* s) {
    s->link.next->previous = s->link.previous;
    s->link.previous->next = s->link.next;
    s->link = {};
    s->flags &= ~1u;
}
} // namespace xmn::zge
