#pragma once
#include "launcher/context.h"
#include "launcher/widgets.h"

namespace xmn::launcher {
enum PageId { PlayPage, GraphicsPage, DisplayPage, ControlsPage, AudioPage, SavesPage, ModsPage, InstallationPage, DiagnosticsPage, PageCount };
struct PageInfo { QString name; const char* icon; };
PageInfo page_info(PageId);
QWidget* make_page(PageId, Context&);

QWidget* make_play_page(Context&);
QWidget* make_graphics_page(Context&);
QWidget* make_display_page(Context&);
QWidget* make_controls_page(Context&);
QWidget* make_audio_page(Context&);
QWidget* make_saves_page(Context&);
QWidget* make_mods_page(Context&);
QWidget* make_installation_page(Context&);
QWidget* make_diagnostics_page(Context&);

// ---- controls bound to one setting; each follows changes made elsewhere ----
template <class Read> void follow(Context& context, QWidget* control, Read refresh) {
    QObject::connect(&context.settings, &SettingsStore::changed, control, [control, refresh] { const QSignalBlocker block(control); refresh(); });
    const QSignalBlocker block(control);
    refresh();
}
// Enabled while the condition on the settings holds.
template <class Condition> void enable_when(Context& context, QWidget* control, Condition condition) {
    follow(context, control, [&context, control, condition] { control->setEnabled(condition(context.settings.get())); });
}

// Where a value lives. Changing one of the graphics switches turns the preset into the player's own choice.
template <class T> struct Field {
    std::function<T(const Settings&)> get;
    std::function<void(Settings&, const T&)> set;
    Field(std::function<T(const Settings&)> g, std::function<void(Settings&, const T&)> s) : get(std::move(g)), set(std::move(s)) {}
    Field(T Settings::* m) : get([m](const Settings& s) { return s.*m; }), set([m](Settings& s, const T& v) { s.*m = v; }) {}
    Field(T Graphics::* m) : get([m](const Settings& s) { return s.graphics().*m; }), set([m](Settings& s, const T& v) { if (s.graphics().*m != v) s.customize().*m = v; }) {}
};

template <class T> struct Option { QString name; T value; };

// A stored value that is not in the list stays selectable, so opening a page never changes a hand-made setting.
template <class T, class Name> Choice* bind_choice(Context& context, Field<T> field, std::vector<Option<T>> options, Name other_name) {
    auto* box = new Choice;
    auto shared = std::make_shared<std::vector<Option<T>>>(std::move(options));
    for (const auto& o : *shared) box->addItem(o.name);
    follow(context, box, [&context, box, field, shared, other_name] {
        const T value = field.get(context.settings.get());
        auto it = std::ranges::find(*shared, value, &Option<T>::value);
        if (it == shared->end()) {
            shared->push_back({other_name(value), value});
            box->addItem(shared->back().name);
            it = shared->end() - 1;
        }
        box->setCurrentIndex(int(it - shared->begin()));
        box->update();
    });
    QObject::connect(box, &QComboBox::currentIndexChanged, box, [&context, field, shared](int i) {
        if (i >= 0) context.settings.change([&](Settings& s) { field.set(s, (*shared)[size_t(i)].value); });
    });
    return box;
}
template <class T> Choice* bind_choice(Context& context, Field<T> field, std::vector<Option<T>> options) {
    return bind_choice(context, std::move(field), std::move(options), [](const T& v) {
        if constexpr (std::is_same_v<T, std::string>) return QString::fromStdString(v);
        else if constexpr (std::is_enum_v<T>) return QString::number(int(v));
        else return QString::number(v);
    });
}
Toggle* bind_toggle(Context&, Field<bool>);
QWidget* bind_slider(Context&, Field<int>, int low, int high, int step); // with the value in percent beside it
Field<int> percent(Field<double>);                                       // 1.5 as 150

// The presets with a sentence for each.
struct PresetInfo { Preset preset; QString name, text; };
std::vector<PresetInfo> preset_infos();
} // namespace xmn::launcher
