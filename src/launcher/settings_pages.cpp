// Graphics, Display and Audio.
#include <QCoreApplication>
#include <QGuiApplication>
#include <QScreen>
#include <QSlider>
#include <SDL3/SDL.h>
#include <cmath>
#include "launcher/pages.h"

namespace xmn::launcher {
namespace {
struct P { Q_DECLARE_TR_FUNCTIONS(SettingsPages) };

QStringList playback_devices() {
    QStringList names;
    if (!SDL_InitSubSystem(SDL_INIT_AUDIO)) return names;
    int count = 0;
    if (auto* ids = SDL_GetAudioPlaybackDevices(&count)) {
        for (int i = 0; i < count; ++i)
            if (const char* name = SDL_GetAudioDeviceName(ids[i])) names << QString::fromUtf8(name);
        SDL_free(ids);
    }
    SDL_QuitSubSystem(SDL_INIT_AUDIO);
    names.removeDuplicates();
    return names;
}

struct Size { int width = 0, height = 0; bool operator==(const Size&) const = default; };
Choice* size_choice(Context& context, int Settings::* width, int Settings::* height, const QString& zero, bool above_screen) {
    QSize largest(1920, 1080);
    for (const auto* screen : QGuiApplication::screens()) largest = largest.expandedTo(screen->size() * screen->devicePixelRatio());
    if (above_screen) largest *= 2;
    const auto name = [](const Size& s) { return QString("%1 × %2").arg(s.width).arg(s.height); };
    std::vector<Option<Size>> options{{zero, {}}};
    for (const Size s : std::initializer_list<Size>{{640, 480}, {800, 600}, {1024, 768}, {1280, 720}, {1280, 800}, {1280, 1024}, {1600, 900}, {1600, 1200}, {1920, 1080}, {1920, 1200}, {2560, 1080}, {2560, 1440}, {2560, 1600}, {3440, 1440}, {3840, 1600}, {3840, 2160}, {5120, 1440}, {5120, 2880}, {7680, 4320}})
        if (s.width <= largest.width() && s.height <= largest.height()) options.push_back({name(s), s});
    const Field<Size> field([=](const Settings& s) { return Size{s.*width, s.*height}; }, [=](Settings& s, const Size& v) { s.*width = v.width; s.*height = v.height; });
    return bind_choice(context, field, options, name);
}
Field<double> fov(double Settings::Fov::* m) { return {[m](const Settings& s) { return s.fov.*m; }, [m](Settings& s, const double& v) { s.fov.*m = v; }}; }
} // namespace

Toggle* bind_toggle(Context& context, Field<bool> field) {
    auto* toggle = new Toggle;
    follow(context, toggle, [&context, toggle, field] { toggle->setChecked(field.get(context.settings.get())); toggle->update(); });
    QObject::connect(toggle, &QAbstractButton::toggled, toggle, [&context, field](bool on) { context.settings.change([&](Settings& s) { field.set(s, on); }); });
    return toggle;
}

QWidget* bind_slider(Context& context, Field<int> field, int low, int high, int step) {
    auto* box = new QWidget;
    auto* row = new QHBoxLayout(box);
    row->setContentsMargins(0, 0, 0, 0);
    row->setSpacing(12);
    auto* slider = new QSlider(Qt::Horizontal);
    slider->setRange(low, high);
    slider->setSingleStep(step);
    slider->setPageStep(step * 2);
    slider->setMinimumWidth(130);
    slider->setMaximumWidth(260);
    auto* label = new QLabel;
    label->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    label->setMinimumWidth(label->fontMetrics().horizontalAdvance("1000 %") + 6);
    row->addWidget(slider, 1);
    row->addWidget(label);
    box->setFocusProxy(slider);
    QObject::connect(box, &QObject::objectNameChanged, slider, [slider](const QString& name) { slider->setObjectName(name + "_slider"); });
    follow(context, slider, [&context, slider, label, field] {
        const int value = field.get(context.settings.get());
        slider->setValue(value);
        label->setText(P::tr("%1%", "percent").arg(value));
    });
    QObject::connect(slider, &QSlider::valueChanged, slider, [&context, field](int v) { context.settings.change([&](Settings& s) { field.set(s, v); }); });
    return box;
}
Field<int> percent(Field<double> f) { return {[f](const Settings& s) { return qRound(f.get(s) * 100); }, [f](Settings& s, const int& v) { f.set(s, v / 100.0); }}; }

// ---- graphics ------------------------------------------------------------------------------------------------
std::vector<PresetInfo> preset_infos() {
    return {
        {Preset::Classic, P::tr("Classic"), P::tr("The original picture, unchanged, as large as your screen.")},
        {Preset::ClassicPlus, P::tr("Classic Plus"), P::tr("The original picture with smooth edges, sharp textures and fluid motion.")},
        {Preset::Low, P::tr("Low"), P::tr("A few improvements for older graphics cards.")},
        {Preset::Medium, P::tr("Medium"), P::tr("Adds shading in corners, a soft glow and better ice.")},
        {Preset::High, P::tr("High"), P::tr("Adds reflections, light shafts and finer shadows.")},
        {Preset::Ultra, P::tr("Ultra"), P::tr("Adds indirect light. For strong graphics cards.")},
        {Preset::Cinematic, P::tr("Cinematic"), P::tr("Ray traced light and shadows, where the graphics card has them.")},
        {Preset::Custom, P::tr("Custom"), P::tr("Your own choice of the switches below.")},
    };
}

QWidget* make_graphics_page(Context& context) {
    auto* page = new Page(P::tr("Graphics"), P::tr("Choose a preset, or change single switches. The rules of the game stay the same with every choice."));
    std::vector<Tile*> tiles;
    for (const auto& info : preset_infos()) {
        auto* tile = new Tile("graphics", info.name, info.text);
        tile->setCheckable(true);
        tile->setObjectName(QString("preset_") + QString::fromStdString(std::string(name_of(info.preset))));
        // Clicking the active one must not toggle it off, so the mark always comes from the settings.
        follow(context, tile, [&context, tile, p = info.preset] { tile->setChecked(context.settings.get().preset == p); tile->update(); });
        QObject::connect(tile, &QAbstractButton::clicked, tile, [&context, p = info.preset] { context.settings.change([&](Settings& s) { s.preset = p; }); });
        tiles.push_back(tile);
    }
    page->body->addWidget(new TileGrid(tiles, 4));

    const QString off = P::tr("Off"), traced = P::tr("Ray traced");
    auto* edges = new Card(P::tr("Edges and textures"));
    const auto times = [](int v) { return QString("%1×").arg(v); };
    edges->add_row(P::tr("Multisampling"), P::tr("Smooths the edges of objects."), bind_choice<int>(context, &Graphics::msaa, {{off, 0}, {times(2), 2}, {times(4), 4}, {times(8), 8}}, times));
    edges->add_row(P::tr("Edge smoothing of the finished picture"), P::tr("Also catches edges inside textures. TAA uses several pictures and is the calmest in motion."),
                   bind_choice<PostAa>(context, &Graphics::post_aa, {{off, PostAa::Off}, {"FXAA", PostAa::Fxaa}, {"SMAA", PostAa::Smaa}, {"TAA", PostAa::Taa}}));
    edges->add_row(P::tr("Texture filter"), {}, bind_choice<TextureFilter>(context, &Graphics::texture_filter, {{P::tr("As in the original"), TextureFilter::Original}, {P::tr("Trilinear"), TextureFilter::Trilinear}}));
    edges->add_row(P::tr("Anisotropic filter"), P::tr("Keeps floors and walls sharp in the distance."), bind_choice<int>(context, &Graphics::anisotropy, {{off, 0}, {times(2), 2}, {times(4), 4}, {times(8), 8}, {times(16), 16}}, times));
    auto* sharpening = bind_slider(context, &Graphics::sharpening, 0, 100, 5);
    edges->add_row(P::tr("Sharpening"), {}, sharpening);
    page->body->addWidget(edges);

    auto* light = new Card(P::tr("Light and shadow"));
    light->body->addWidget(text_label(P::tr("Ray tracing needs Vulkan and a graphics card that supports it. Without them the next lower choice is used."), "muted"));
    light->add_row(P::tr("Shadows"), {}, bind_choice<Shadows>(context, &Graphics::shadows, {{P::tr("As in the original"), Shadows::Original}, {P::tr("Medium"), Shadows::Medium}, {P::tr("High"), Shadows::High}, {P::tr("Ultra"), Shadows::Ultra}, {traced, Shadows::RayTraced}}));
    auto* contact = bind_toggle(context, &Graphics::contact_shadows);
    contact->setObjectName("contact_shadows");
    light->add_row(P::tr("Contact shadows"), P::tr("Small shadows where things touch."), contact);
    light->add_row(P::tr("Shading in corners"), P::tr("Ambient occlusion."), bind_choice<AmbientOcclusion>(context, &Graphics::ambient_occlusion, {{off, AmbientOcclusion::Off}, {"SSAO", AmbientOcclusion::Ssao}, {"GTAO", AmbientOcclusion::Gtao}, {traced, AmbientOcclusion::RayTraced}}));
    light->add_row(P::tr("Reflections"), {}, bind_choice<Reflections>(context, &Graphics::reflections, {{off, Reflections::Off}, {P::tr("From the picture"), Reflections::ScreenSpace}, {traced, Reflections::RayTraced}}));
    light->add_row(P::tr("Indirect light"), P::tr("Lit surfaces colour what is next to them."), bind_choice<GlobalIllumination>(context, &Graphics::global_illumination, {{off, GlobalIllumination::Off}, {P::tr("From the picture"), GlobalIllumination::ScreenSpace}, {traced, GlobalIllumination::RayTraced}}));
    light->add_row(P::tr("Light shafts and haze"), {}, bind_choice<Volumetrics>(context, &Graphics::volumetrics, {{off, Volumetrics::Off}, {P::tr("Low"), Volumetrics::Low}, {P::tr("High"), Volumetrics::High}}));
    page->body->addWidget(light);

    auto* colour = new Card(P::tr("Brightness and glow"));
    colour->add_row(P::tr("Glow"), P::tr("In addition to that of the game."), bind_slider(context, &Graphics::bloom, 0, 100, 5));
    colour->add_row(P::tr("Tone curve"), P::tr("How bright light is brought into the range of the screen."), bind_choice<ToneMap>(context, &Graphics::tone_map, {{P::tr("As in the original"), ToneMap::Off}, {"ACES", ToneMap::Aces}, {"AgX", ToneMap::Agx}}));
    const auto stops = [](double v) { return P::tr("%1 stops").arg(QLocale().toString(v, 'f', 1)); };
    auto* exposure = bind_choice<double>(context, &Graphics::exposure, {{stops(-2), -2}, {stops(-1), -1}, {stops(-0.5), -0.5}, {P::tr("Normal"), 0}, {stops(0.5), 0.5}, {stops(1), 1}, {stops(2), 2}}, stops);
    auto* adapt = bind_toggle(context, &Graphics::auto_exposure);
    for (auto* w : std::initializer_list<QWidget*>{exposure, adapt}) enable_when(context, w, [](const Settings& s) { return s.graphics().tone_map != ToneMap::Off; });
    colour->add_row(P::tr("Exposure"), P::tr("Needs a tone curve."), exposure);
    colour->add_row(P::tr("Adapt to the scene"), P::tr("Like the eye, in dark corridors and in snow."), adapt);
    page->body->addWidget(colour);

    auto* effects = new Card(P::tr("Effects and motion"));
    effects->add_row(P::tr("Soft particles"), P::tr("Smoke and sparks without hard edges at walls."), bind_toggle(context, &Graphics::soft_particles));
    effects->add_row(P::tr("Better ice"), P::tr("Ice bends and reflects light."), bind_toggle(context, &Graphics::improved_ice));
    effects->add_row(P::tr("Fluid motion"), P::tr("Draws pictures between two steps of the game. Its speed does not change."), bind_toggle(context, &Graphics::frame_interpolation));
    const auto far = [](double v) { return v == 1 ? P::tr("As in the original") : QLocale().toString(v) + "×"; };
    effects->add_row(P::tr("Viewing distance"), {}, bind_choice<double>(context, &Graphics::draw_distance, {{far(1), 1}, {far(1.5), 1.5}, {far(2), 2}, {far(3), 3}, {far(4), 4}}, far));
    page->body->addWidget(effects);
    return page;
}

// ---- display -------------------------------------------------------------------------------------------------
QWidget* make_display_page(Context& context) {
    auto* page = new Page(P::tr("Display"), P::tr("Changes are saved right away and used the next time the game starts."));
    auto* window = new Card(P::tr("Window"));
    window->add_row(P::tr("Window mode"), {}, bind_choice<WindowMode>(context, &Settings::window_mode, {{P::tr("Window"), WindowMode::Windowed}, {P::tr("Borderless full screen"), WindowMode::Borderless}, {P::tr("Exclusive full screen"), WindowMode::Exclusive}}));
    auto* size = size_choice(context, &Settings::width, &Settings::height, P::tr("Automatic"), false);
    size->setObjectName("resolution");
    enable_when(context, size, [](const Settings& s) { return s.window_mode != WindowMode::Borderless; });
    window->add_row(P::tr("Resolution"), P::tr("Of the window, or of the screen in exclusive mode. Borderless always has the size of the desktop."), size);
    std::vector<Option<int>> displays;
    // SDL lists the primary display first; the game uses the same order.
    auto screens = QGuiApplication::screens();
    if (auto* primary = QGuiApplication::primaryScreen()) { screens.removeOne(primary); screens.prepend(primary); }
    for (const auto* s : screens) displays.push_back({s->name().isEmpty() ? QString::number(displays.size() + 1) : QString("%1: %2").arg(displays.size() + 1).arg(s->name()), int(displays.size())});
    window->add_row(P::tr("Screen"), {}, bind_choice<int>(context, &Settings::display, displays, [](int v) { return P::tr("%1: not connected").arg(v + 1); }));
    window->add_row(P::tr("Full sharpness on scaled desktops"), P::tr("Uses every pixel of the screen. Off draws fewer pixels and is faster."), bind_toggle(context, &Settings::hidpi));
    page->body->addWidget(window);

    auto* picture = new Card(P::tr("Picture"));
    picture->add_row(P::tr("Shape of the picture"), P::tr("The picture is never stretched."),
                     bind_choice<Aspect>(context, &Settings::aspect, {{P::tr("Fill the window"), Aspect::Window}, {P::tr("4:3 with bars"), Aspect::Original}, {P::tr("16:9 with bars"), Aspect::Widescreen}}));
    auto* render = size_choice(context, &Settings::render_width, &Settings::render_height, P::tr("Size of the window"), true);
    render->setObjectName("render_size");
    picture->add_row(P::tr("Drawn at"), P::tr("Smaller is faster. Larger than the window is smoother."), render);
    picture->add_row(P::tr("Size of displays and texts"), P::tr("Health, targets and hints in the game."), bind_slider(context, percent(&Settings::hud_scale), 50, 200, 10));
    picture->add_row("HDR", P::tr("Brighter highlights on HDR screens. Needs a desktop with HDR switched on."), bind_toggle(context, &Settings::hdr));
    page->body->addWidget(picture);
    auto* white = new Card("HDR");
    white->setObjectName("hdr");
    white->add_row(P::tr("Brightness of white"), P::tr("For texts, displays and the picture itself, in cd/m². Highlights of the improved picture go beyond it."),
                   bind_slider(context, Field<int>([](const Settings& s) { return int(std::lround(s.paper_white)); }, [](Settings& s, const int& v) { s.paper_white = v; }), 80, 500, 10));
    follow(context, white, [&context, white] { white->setVisible(context.settings.get().hdr); });
    page->body->addWidget(white);

    auto* camera = new Card(P::tr("Field of view"));
    camera->body->addWidget(text_label(P::tr("Every camera of the game keeps its own angle. 100% is that of the original; wide screens show more at the sides by themselves."), "muted"));
    for (const auto& [name, member] : {std::pair{QString("Wolverine"), &Settings::Fov::wolverine}, {QString("Nightcrawler"), &Settings::Fov::nightcrawler}, {QString("Iceman"), &Settings::Fov::iceman}, {P::tr("Cutscenes"), &Settings::Fov::cinematic}})
        camera->add_row(name, {}, bind_slider(context, percent(fov(member)), 50, 160, 5));
    camera->add_row(P::tr("Camera distance"), P::tr("For the cameras that follow a character."), bind_slider(context, percent(&Settings::camera_distance), 50, 200, 5));
    page->body->addWidget(camera);

    auto* comfort = new Card(P::tr("Comfort"));
    comfort->add_row(P::tr("Subtitles"), {}, bind_choice<Subtitles>(context, &Settings::subtitles, {{P::tr("As set in the game"), Subtitles::Game}, {P::tr("Always on"), Subtitles::On}, {P::tr("Always off"), Subtitles::Off}}));
    comfort->add_row(P::tr("Films in the language of the game"), P::tr("French, Spanish and Italian voices are in the films, but the original always plays the English ones."), bind_toggle(context, &Settings::localized_films));
    comfort->add_row(P::tr("Camera shake"), {}, bind_slider(context, &Settings::screen_shake, 0, 100, 10));
    comfort->add_row(P::tr("Reduce flashing"), P::tr("Softens sudden changes of brightness. It cannot remove every flash."), bind_toggle(context, &Settings::reduced_flashing));
    page->body->addWidget(comfort);

    auto* smooth = new Card(P::tr("Speed and graphics card"));
    smooth->add_row(P::tr("Graphics system"), P::tr("Automatic picks the best one for your computer."),
                    bind_choice<Backend>(context, &Settings::renderer, {{P::tr("Automatic"), Backend::Auto}, {"Vulkan", Backend::Vulkan}, {"OpenGL", Backend::OpenGL}}));
    smooth->add_row(P::tr("Vertical sync"), P::tr("Prevents torn pictures."), bind_toggle(context, &Settings::vsync));
    const auto fps = [](int v) { return P::tr("%1 frames per second").arg(v); };
    std::vector<Option<int>> limits{{P::tr("No limit"), 0}}, background;
    for (const int v : {30, 60, 90, 120, 144, 165, 240}) limits.push_back({fps(v), v});
    for (const int v : {5, 10, 15, 30, 60}) background.push_back({fps(v), v});
    smooth->add_row(P::tr("Frame rate limit"), P::tr("The speed of the game does not depend on it."), bind_choice<int>(context, &Settings::fps_limit, limits, fps));
    smooth->add_row(P::tr("In the background"), P::tr("Lower rate while another window is in front. Saves battery."), bind_choice<int>(context, &Settings::background_fps, background, fps));
    page->body->addWidget(smooth);
    return page;
}

// ---- audio ---------------------------------------------------------------------------------------------------
QWidget* make_audio_page(Context& context) {
    auto* page = new Page(P::tr("Audio"));
    auto* volume = new Card(P::tr("Volume"));
    volume->body->addWidget(text_label(P::tr("These come on top of the volumes set inside the game."), "muted"));
    auto* master = bind_slider(context, &Settings::master_volume, 0, 100, 5);
    master->setObjectName("master_volume");
    volume->add_row(P::tr("Overall"), {}, master);
    volume->add_row(P::tr("Music"), {}, bind_slider(context, &Settings::music_volume, 0, 100, 5));
    volume->add_row(P::tr("Sound effects"), {}, bind_slider(context, &Settings::effects_volume, 0, 100, 5));
    volume->add_row(P::tr("Voices"), {}, bind_slider(context, &Settings::voice_volume, 0, 100, 5));
    page->body->addWidget(volume);
    auto* output = new Card(P::tr("Output"));
    std::vector<Option<std::string>> devices{{P::tr("System default"), {}}};
    for (const auto& name : playback_devices()) devices.push_back({name, name.toStdString()});
    output->add_row(P::tr("Audio device"), P::tr("System default follows the choice in your desktop settings."),
                    bind_choice<std::string>(context, &Settings::audio_device, devices, [](const std::string& v) { return P::tr("%1 (not connected)").arg(QString::fromStdString(v)); }));
    auto* channels = bind_choice<Channels>(context, &Settings::channels, {{P::tr("Automatic"), Channels::Auto}, {P::tr("Stereo"), Channels::Stereo}, {"5.1", Channels::Surround51}, {"7.1", Channels::Surround71}});
    channels->setObjectName("channels");
    enable_when(context, channels, [](const Settings& s) { return !s.hrtf; });
    output->add_row(P::tr("Speakers"), {}, channels);
    auto* hrtf = bind_toggle(context, &Settings::hrtf);
    hrtf->setObjectName("hrtf");
    output->add_row(P::tr("3D sound for headphones"), P::tr("Lets you hear where a sound comes from, also from behind. Uses stereo."), hrtf);
    page->body->addWidget(output);
    return page;
}
} // namespace xmn::launcher
