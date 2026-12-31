#include "zge/original.h"
#include "zge/memory.h"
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
XmlScope* delete_scope(XmlScope* s, uint32_t release) {
    s->table = original::kScopeLoaderTable;
    if (s->flags & 1) remove(s);
    if (release & 1) operator_delete(s);
    return s;
}
XmlScopes* delete_scopes(XmlScopes* all, uint32_t release) {
    all->table = original::kXmlScopesTable;
    while (all->scopes.next.get() != &all->scopes) remove(reinterpret_cast<XmlScope*>(reinterpret_cast<uint8_t*>(all->scopes.next.get()) - offsetof(XmlScope, link)));
    if (release & 1) operator_delete(all);
    return all;
}
XmlDocument* delete_document(XmlDocument* xml, uint32_t release) {
    xml->destroy();
    if (release & 1) operator_delete(xml);
    return xml;
}
PlaceArray* delete_places(PlaceArray* places, uint32_t release) {
    places->table = original::kPlaceArrayTable;
    places->clear();
    operator_delete(places->items.get());
    if (release & 1) operator_delete(places);
    return places;
}
bool load(XmlLoader* loader, const char* path, uint32_t passed_on, uint32_t passed_on_too) {
    const port::Temporary<XmlDocument> document;
    XmlDocument* const xml = &*document;
    xml->create();
    if (!xml->load(path)) {
        xml->destroy();
        return false;
    }
    const bool good = loader->read_all(xml, const_cast<char*>(path), passed_on, false, passed_on_too); // the path is what is read into
    xml->destroy();
    return good;
}
} // namespace xmn::zge
