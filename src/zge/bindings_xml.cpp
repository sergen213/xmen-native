// The XML reader and the values of attributes.
#include "zge/bind.h"
#include "zge/bindings.h"
#include "zge/xml.h"
#include "zge/xml_loader.h"

namespace xmn::zge {
namespace {
using port::At;
using port::function;
using port::function_std;
using port::method;
using port::registers;
using port::registers_std;

template <auto F> struct Whole;                         // these set all of eax
template <class... A, bool (*F)(A...)> struct Whole<F> { static int call(A... a) { return F(a...); } };

constexpr port::Binding kXml[] = {
    method<&delete_scope>(0x409a10, "zge::XmlScope.delete"),
    method<&delete_scopes>(0x422790, "zge::XmlScopes.delete"),
    method<&delete_document>(0x407860, "zge::XmlDocument.delete"),
    method<&delete_places>(0x408f90, "zge::PlaceArray.delete"),
    method<&load>(0x4227b0, "zge::XmlLoader.load"),
    method<plain<&XmlDocument::create>>(0x407800, "zge::XmlDocument.create"),
    method<plain<&XmlDocument::destroy>>(0x407880, "zge::XmlDocument.destroy"),
    method<plain<&XmlDocument::rewind>>(0x407900, "zge::XmlDocument.rewind"),
    registers_std<plain<&XmlDocument::set>, At::Eax, At::Stack, At::Eax>(0x4079c0, "zge::XmlDocument.set"),
    method<plain<&XmlDocument::load>>(0x407c10, "zge::XmlDocument.load"),
    method<plain<&XmlDocument::next>>(0x407dc0, "zge::XmlDocument.next"),
    registers<plain<&XmlDocument::next_child>, At::Eax, At::Esi, At::Eax>(0x407e90, "zge::XmlDocument.next_child"),
    method<plain<&XmlDocument::into>>(0x407f50, "zge::XmlDocument.into"),
    method<plain<&XmlDocument::out_of>>(0x407fd0, "zge::XmlDocument.out_of"),
    registers<plain<&XmlDocument::name>, At::Eax, At::Ecx, At::Eax>(0x4080b0, "zge::XmlDocument.name"),
    method<plain<&XmlDocument::hashed_name>>(0x408120, "zge::XmlDocument.hashed_name"),
    method<plain<&XmlDocument::attribute>>(0x4081e0, "zge::XmlDocument.attribute"),
    method<plain<&XmlDocument::parse_element>>(0x408350, "zge::XmlDocument.parse_element"),
    registers<plain<&XmlDocument::seek>, At::Eax, At::Edi, At::Eax, At::Edx>(0x408840, "zge::XmlDocument.seek"),
    function_std<plain<&XmlDocument::next_token>>(0x408870, "zge::XmlDocument.next_token"),
    registers_std<plain<&XmlDocument::find_element>, At::Eax, At::Stack, At::Ebx, At::Ecx, At::Edx>(0x408a10, "zge::XmlDocument.find_element"),
    registers<plain<&XmlDocument::name_of>, At::Eax, At::Esi, At::Ebx, At::Eax>(0x408ae0, "zge::XmlDocument.name_of"),
    registers_std<plain<&XmlDocument::find_attribute>, At::Eax, At::Stack, At::Esi, At::Eax>(0x408b50, "zge::XmlDocument.find_attribute"),
    registers_std<plain<&XmlDocument::attribute_of>, At::Eax, At::Edi, At::Ebx, At::Eax, At::Stack>(0x408be0, "zge::XmlDocument.attribute_of"),
    registers_std<plain<&token_is>, At::Eax, At::Ecx, At::Stack, At::Edi>(0x4077b0, "zge::token_is"),
    registers_std<plain<&XmlDocument::plain_text>, At::Eax, At::Stack, At::Stack, At::Eax, At::Stack>(0x408c60, "zge::XmlDocument.plain_text"),
    registers<plain<&PlaceArray::create>, At::Eax, At::Esi, At::Eax, At::Edi>(0x408ec0, "zge::PlaceArray.create"),
    registers<plain<&PlaceArray::resize>, At::None, At::Eax, At::Edi>(0x408f10, "zge::PlaceArray.resize"),
    registers_std<plain<&PlaceArray::push_back>, At::None, At::Ebx, At::Stack>(0x408fd0, "zge::PlaceArray.push_back"),
    registers<plain<&PlaceArray::reserve>, At::None, At::Esi, At::Eax>(0x409050, "zge::PlaceArray.reserve"),
    registers<plain<&PlaceArray::clear>, At::None, At::Edi>(0x4090a0, "zge::PlaceArray.clear"),
    function<&split_call>(0x40a570, "zge::split_call"),
    function<&Whole<&read_number>::call>(0x40a670, "zge::read_number"),
    function<&Whole<&read_byte>::call>(0x40a740, "zge::read_byte"),
    function<&Whole<&read_flag>::call>(0x40a780, "zge::read_flag"),
    function<&Whole<&read_name>::call>(0x40a8c0, "zge::read_name"),
    function<&Whole<&read_range>::call>(0x40a9c0, "zge::read_range"),
};
} // namespace
std::vector<std::span<const port::Binding>> xml_bindings() { return {kXml}; }
} // namespace xmn::zge
