#include "editor/cli.h"

#include "common/export.h"
#include "core/config.h"
#include "core/log.h"
#include "core/paths.h"
#include "editor/model_import.h"
#include "editor/picture.h"
#include "editor/project.h"
#include "editor/views.h"
#include "editor/window.h"
#include "installer/installer.h"
#include "version.h"

#include <charconv>
#include <cmath>
#include <fstream>
#include <iostream>
#include <numbers>

namespace xmn::editor {
using namespace formats;

const char* const help_text = R"(xmen-editor: looks into your own copy of X-Men: The Official Game and makes mods for it

The installation is only read. Changes live in a project folder of yours and become a mod that the launcher installs.

  xmen-editor [--open PATH]...   open the window, with a level (Alk.AlkWOB) or a file (assets/npc.zal|Name)
  --project DIR                  open this project
  --game-dir DIR                 folder of the game (default: the installation that xmen-native uses)
  --config-dir DIR, --data-dir DIR   as for xmen-native
  --renderer vulkan|opengl       graphics interface
  --scale N                      size of letters and buttons (default: that of the display)

Without a window
  --list-levels                  the names of all levels
  --render-level LEVEL --out FILE.png     --size WxH, --camera X,Y,Z,YAW,PITCH[,FOV], --show LIST, --project DIR
  --render-model PATH --out FILE.png      --geometry N, --all, --animation PATH, --time SECONDS
        LIST: helpers,hidden,collision,lights,places,particles,grids,graphs,paths,volumes,normals,shadows,wireframe
  --check-levels [LIST]          open and draw every level; --json FILE writes the numbers, --out DIR the pictures
  --check-models                 the same for every file and archive entry with models
  --validate-mod DIR             check a mod, or a project, for mistakes
  --export-mod PROJECT --out DIR|FILE.zip
  --new-project DIR ID NAME
  --set-value PROJECT FILE.xml ELEMENT ATTRIBUTE VALUE      ELEMENT: "TuningMenu > Menu[Name=General] > ..."; its end is enough
  --replace-texture PROJECT FILE.txr TEXTURE PICTURE.png
  --move-object PROJECT FILE.ins OBJECT --position X,Y,Z [--rotation X,Y,Z,W]
  --add-model PROJECT SCENE.zit NAME MODEL.glb --position X,Y,Z [--rotation X,Y,Z,W] [--zoom SCALE] [--collision box|hull]
  --ui-shot FILE.png             picture of the window itself; --size, --scale, --open, --project, --script FILE
  --gpu-validation | --version | --help
)";

namespace {
std::vector<std::string> split(std::string_view text, char at = ',') {
    std::vector<std::string> out;
    while (!text.empty()) {
        const auto end = std::min(text.find(at), text.size());
        out.emplace_back(text.substr(0, end));
        text.remove_prefix(std::min(end + 1, text.size()));
    }
    return out;
}
} // namespace

Options parse_options(const std::vector<std::string>& args) {
    using Task = Options::Task;
    Options o;
    std::size_t at = 0;
    const auto value = [&]() -> std::string {
        if (at < args.size()) return args[at++];
        if (o.error.empty()) o.error = args.back() + " needs a value";
        return {};
    };
    const auto numbers = [&](std::size_t count, std::size_t most = 0) {
        std::vector<float> out;
        const std::string text = value();
        for (const auto& part : split(text)) {
            float v = 0;
            const auto [end, code] = std::from_chars(part.data(), part.data() + part.size(), v);
            if (code != std::errc{} || end != part.data() + part.size()) o.error = "'" + part + "' is not a number";
            out.push_back(v);
        }
        if ((out.size() < count || out.size() > std::max(count, most)) && o.error.empty()) o.error = std::format("'{}' does not have {} numbers", text, count);
        return out;
    };
    const auto task = [&](Task t, std::size_t count) {
        o.task = t;
        for (std::size_t i = 0; i < count; ++i) o.values.push_back(value());
    };
    while (at < args.size() && o.error.empty()) {
        const std::string& a = args[at++];
        if (a == "--help" || a == "-h") o.task = Task::Help;
        else if (a == "--version") o.task = Task::Version;
        else if (a == "--game-dir") o.game_dir = value();
        else if (a == "--data-dir") o.data_dir = value();
        else if (a == "--config-dir") o.config_dir = value();
        else if (a == "--project") o.project = value();
        else if (a == "--out") o.out = value();
        else if (a == "--json") o.json = value();
        else if (a == "--open") o.open.push_back(value());
        else if (a == "--show") o.show = split(value());
        else if (a == "--animation") o.animation = value();
        else if (a == "--script") o.script = value();
        else if (a == "--collision") o.collision = value();
        else if (a == "--time") o.time = numbers(1)[0];
        else if (a == "--zoom") o.zoom = numbers(1)[0];
        else if (a == "--scale") o.scale = numbers(1)[0];
        else if (a == "--geometry") o.geometry = std::size_t(std::max(0.f, numbers(1)[0]));
        else if (a == "--all") o.all = true;
        else if (a == "--gpu-validation") o.validation = true;
        else if (a == "--camera") o.camera = numbers(5, 6);
        else if (a == "--position") o.position = numbers(3);
        else if (a == "--rotation") o.rotation = numbers(4);
        else if (a == "--size") {
            const auto parts = split(value(), 'x');
            const auto number = [&](const std::string& s) {
                std::uint32_t v = 0;
                const auto [end, code] = std::from_chars(s.data(), s.data() + s.size(), v);
                if (code != std::errc{} || end != s.data() + s.size() || v < 64 || v > 8192) o.error = "a size looks like 1920x1080";
                return v;
            };
            if (parts.size() != 2) o.error = "a size looks like 1920x1080";
            else o.width = number(parts[0]), o.height = number(parts[1]);
        } else if (a == "--renderer") {
            const std::string name = value();
            if (name != "vulkan" && name != "opengl") o.error = "--renderer takes vulkan or opengl";
            o.api = name == "opengl" ? gpu::Api::OpenGL : gpu::Api::Vulkan;
            o.api_chosen = true;
        } else if (a == "--list-levels") o.task = Task::ListLevels;
        else if (a == "--render-level") task(Task::RenderLevel, 1);
        else if (a == "--render-model") task(Task::RenderModel, 1);
        else if (a == "--check-levels") {
            o.task = Task::CheckLevels;
            if (at < args.size() && !args[at].starts_with("--")) o.values = split(args[at++]);
        } else if (a == "--check-models") o.task = Task::CheckModels;
        else if (a == "--validate-mod") task(Task::ValidateMod, 1);
        else if (a == "--export-mod") task(Task::ExportMod, 1);
        else if (a == "--new-project") task(Task::NewProject, 3);
        else if (a == "--set-value") task(Task::SetValue, 5);
        else if (a == "--replace-texture") task(Task::ReplaceTexture, 4);
        else if (a == "--move-object") task(Task::MoveObject, 3);
        else if (a == "--add-model") task(Task::AddModel, 4);
        else if (a == "--ui-shot") { o.task = Task::UiShot; o.out = value(); }
        else if (a.starts_with("--")) o.error = "unknown option: " + a;
        else o.open.push_back(a);
    }
    if (o.error.empty() && (o.task == Task::RenderLevel || o.task == Task::RenderModel || o.task == Task::ExportMod) && o.out.empty()) o.error = "--out is missing";
    if (o.error.empty() && (o.task == Task::MoveObject || o.task == Task::AddModel) && !o.position) o.error = "--position is missing";
    if (o.error.empty() && !o.collision.empty() && o.collision != "box" && o.collision != "hull") o.error = "--collision takes box or hull";
    return o;
}

fs::path find_game(const Options& o) {
    if (!o.game_dir.empty()) return o.game_dir;
    Paths paths = Paths::from_environment();
    if (!o.data_dir.empty()) paths.data = o.data_dir;
    if (!o.config_dir.empty()) paths.config = o.config_dir;
    if (const auto settings = Settings::load(paths.config_file()); !settings.game_dir.empty()) return settings.game_dir;
    for (const auto& i : installer::list_installations(paths)) return i.game_dir;
    return {};
}

namespace {
int fail_with(const std::string& text) {
    std::cerr << text << '\n';
    return 1;
}

Overlays overlays_of(const std::vector<std::string>& names, ViewOptions& view, std::string& error) {
    Overlays o;
    const std::pair<std::string_view, bool*> known[] = {
        {"helpers", &o.helpers}, {"hidden", &o.hidden}, {"collision", &o.collision}, {"lights", &o.lights}, {"places", &o.points}, {"particles", &o.particles}, {"grids", &o.grids},
        {"graphs", &o.graphs}, {"paths", &o.splines}, {"volumes", &o.volumes}, {"normals", &o.normals}, {"shadows", &o.shadows}, {"wireframe", &view.wireframe}};
    o.lights = false;
    for (const auto& name : names) {
        const auto it = std::ranges::find(known, name, &std::pair<std::string_view, bool*>::first);
        if (it == std::end(known)) error = "--show does not know " + name;
        else *it->second = true;
    }
    return o;
}

// The share of pixels that are not background.
double covered(const Image& image) {
    std::size_t count = 0;
    for (std::size_t i = 0; i < image.rgba.size(); i += 4) count += std::memcmp(&image.rgba[i], &image.rgba[0], 3) != 0;
    return image.rgba.empty() ? 0 : double(count) / (double(image.rgba.size()) / 4);
}

// A place from which a level can be seen: a point where characters start or walk, looking along the longer side. Else from above.
Camera camera_of(const Options& o, const Level& level, float aspect) {
    Camera c;
    if (o.camera) {
        const auto& v = *o.camera;
        c.position = {v[0], v[1], v[2]};
        c.yaw = v[3] * std::numbers::pi_v<float> / 180, c.pitch = v[4] * std::numbers::pi_v<float> / 180;
        if (v.size() > 5) c.field = std::clamp(v[5], 1.f, 170.f) * std::numbers::pi_v<float> / 180;
        return c;
    }
    c.pitch = -0.7f, c.yaw = 0.6f;
    c.frame(level.bounds, aspect);
    return c;
}

class Studio { // a device without a window
public:
    explicit Studio(const Options& o) {
        gpu::DeviceDesc d;
        d.validation = o.validation;
        device_ = gpu::create_device(o.api, d, error_);
        if (!device_ && !o.api_chosen) device_ = gpu::create_device(gpu::Api::OpenGL, d, error_);
        if (device_) renderer_ = std::make_unique<Renderer>(*device_);
    }
    explicit operator bool() const { return device_ != nullptr; }
    const std::string& error() const { return error_; }
    Renderer& renderer() { return *renderer_; }
    // Runs `f` in a frame of its own; it fills the picture.
    Result<Image> draw(std::uint32_t width, std::uint32_t height, const std::function<void(Picture3D&)>& f) {
        device_->begin_frame();
        Picture3D picture;
        f(picture);
        gpu::Texture* t = renderer_->render(0, width, height, picture);
        Image image;
        if (t) image = read_back(*device_, t);
        device_->end_frame();
        if (device_->lost()) return fail("the graphics device was lost");
        if (!t) return fail("{}", renderer_->error());
        return image;
    }

private:
    std::string error_;
    std::unique_ptr<gpu::Device> device_;
    std::unique_ptr<Renderer> renderer_;
};

struct Missing { std::size_t geometry = 0, textures = 0, instances = 0; };
Missing missing_in(const Level& level) {
    Missing out;
    for (std::size_t s = 0; s < level.scenes.size(); ++s) {
        const auto& scene = level.scenes[s];
        if (scene.support) continue;
        for (const auto& i : scene.instances.instances) {
            ++out.instances;
            out.geometry += i.geometry && level.geometry(s, i.geometry).scene < 0;
        }
        for (const auto& m : scene.textures.materials) out.textures += m.texture && level.texture(s, m.texture).scene < 0;
    }
    return out;
}

int render_level(const Library& library, Overlay& overlay, const Options& o) {
    const auto* info = library.find_level(o.values[0]);
    if (!info) return fail_with("there is no level " + o.values[0] + "; see --list-levels");
    const auto level = load_level(library, overlay, *info);
    if (!level) return fail_with(level.error());
    for (const auto& p : level->problems) std::cerr << "note: " << p << '\n';
    ViewOptions view;
    std::string error;
    const Overlays overlays = overlays_of(o.show, view, error);
    if (!error.empty()) return fail_with(error);
    Studio studio(o);
    if (!studio) return fail_with("no graphics driver works: " + studio.error());
    LevelView scene(studio.renderer());
    const std::uint32_t width = o.width ? o.width : 1280, height = o.height ? o.height : 720;
    const auto image = studio.draw(width, height, [&](Picture3D& p) {
        scene.update(*level);
        p.camera = camera_of(o, *level, float(width) / float(height));
        p.options = view;
        scene.fill(p, *level, overlays, {}, nullptr);
    });
    if (!image) return fail_with(image.error());
    if (const auto e = save_png(*image, o.out); !e.empty()) return fail_with(e);
    std::cout << std::format("{}: {} objects, {} triangles, {:.0f} percent of the picture covered\n", info->name, scene.objects(), scene.faces(), covered(*image) * 100);
    return 0;
}

int render_model(const Library& library, Overlay& overlay, const Options& o) {
    const auto model = load_model(library, overlay, o.values[0]);
    if (!model) return fail_with(model.error());
    if (model->geometry.empty()) return fail_with(o.values[0] + " has no models");
    ModelOptions options;
    options.geometry = std::min(o.geometry, model->geometry.size() - 1);
    options.all = o.all;
    options.skeleton = false;
    Pose pose;
    if (!o.animation.empty()) {
        const auto data = overlay.load(o.animation);
        const auto list = data ? read_animation_file(data->bytes) : fail("{}", data.error());
        if (!list) return fail_with(list.error());
        const Skeleton* skeleton = model->skeleton(options.geometry, 0);
        if (list->empty() || !skeleton) return fail_with("there is no animation, or no skeleton for it");
        std::cout << std::format("the animation moves {} of {} bones, {:.2f} seconds\n", driven_bones((*list)[0], *skeleton), skeleton->bones.size(), (*list)[0].duration());
        pose = pose_at((*list)[0], *skeleton, o.time);
        options.pose = &pose;
    }
    ViewOptions view;
    std::string error;
    const Overlays overlays = overlays_of(o.show, view, error);
    if (!error.empty()) return fail_with(error);
    options.normals = overlays.normals, options.collision = overlays.collision, options.shadow = overlays.shadows;
    Studio studio(o);
    if (!studio) return fail_with("no graphics driver works: " + studio.error());
    ModelView scene(studio.renderer());
    const std::uint32_t width = o.width ? o.width : 1024, height = o.height ? o.height : 1024;
    const auto image = studio.draw(width, height, [&](Picture3D& p) {
        scene.set(*model);
        p.camera.yaw = std::numbers::pi_v<float> * 0.85f, p.camera.pitch = -0.2f;
        p.camera.frame(ModelView::bounds(*model, options), float(width) / float(height));
        if (o.camera) p.camera = camera_of(o, {}, 1);
        p.options = view;
        scene.fill(p, *model, options);
    });
    if (!image) return fail_with(image.error());
    if (const auto e = save_png(*image, o.out); !e.empty()) return fail_with(e);
    std::cout << std::format("{}: {} models, {} textures, {:.0f} percent of the picture covered\n", o.values[0], model->geometry.size(), model->textures.size(), covered(*image) * 100);
    return 0;
}

int check_levels(const Library& library, Overlay& overlay, const Options& o) {
    Studio studio(o);
    if (!studio) return fail_with("no graphics driver works: " + studio.error());
    json report = json::array();
    int opened = 0, failed = 0;
    std::error_code ignored;
    if (!o.out.empty()) fs::create_directories(o.out, ignored);
    for (const auto& info : library.levels()) {
        if (!o.values.empty() && std::ranges::none_of(o.values, [&](const std::string& v) { return library.find_level(v) == &info || (v == "campaign" && info.mission >= 0); })) continue;
        json entry{{"level", info.name}, {"mission", info.mission}};
        const auto level = load_level(library, overlay, info);
        std::string error;
        if (!level) error = level.error();
        else {
            LevelView scene(studio.renderer());
            const auto image = studio.draw(o.width ? o.width : 640, o.height ? o.height : 360, [&](Picture3D& p) {
                scene.update(*level);
                p.camera = camera_of(o, *level, 16 / 9.f);
                scene.fill(p, *level, {.lights = false}, {}, nullptr);
            });
            const auto missing = missing_in(*level);
            entry.update({{"scenes", level->scenes.size()}, {"instances", missing.instances}, {"without_geometry", missing.geometry}, {"materials_without_texture", missing.textures},
                          {"drawn_objects", scene.objects()}, {"triangles", scene.faces()}, {"covered", image ? covered(*image) : 0}, {"problems", level->problems}});
            if (!image) error = image.error();
            else if (scene.objects() && covered(*image) < 0.001) error = "the picture is empty";
            if (image && !o.out.empty()) save_png(*image, o.out / (info.name + ".png"));
        }
        if (!error.empty()) entry["error"] = error;
        (error.empty() ? opened : failed)++;
        std::cout << std::format("{:4} {:24} {}\n", error.empty() ? "ok" : "FAIL", info.name,
                                 error.empty() ? std::format("{} objects, {} triangles, {} without geometry, {} problems", entry["drawn_objects"].get<std::size_t>(), entry["triangles"].get<std::size_t>(),
                                                             entry["without_geometry"].get<std::size_t>(), entry["problems"].size())
                                               : error)
                  << std::flush;
        report.push_back(std::move(entry));
    }
    std::cout << std::format("{} levels opened and drawn, {} failed\n", opened, failed);
    if (!o.json.empty()) std::ofstream(o.json) << report.dump(1, ' ', false, json::error_handler_t::replace) << '\n';
    return failed ? 1 : 0;
}

int check_models(const Library& library, Overlay& overlay, const Options& o) {
    Studio studio(o);
    if (!studio) return fail_with("no graphics driver works: " + studio.error());
    json report = json::array();
    int drawn = 0, empty = 0, failed = 0;
    std::size_t models = 0;
    std::error_code ignored;
    if (!o.out.empty()) fs::create_directories(o.out, ignored);
    for (const auto& item : library.items()) {
        if (item.kind != Kind::Geometry && item.kind != Kind::Character) continue;
        const auto model = load_model(library, overlay, item.path);
        std::string error;
        if (!model) error = model.error();
        else if (std::ranges::all_of(model->geometry, [](const Geometry& g) { return g.levels.empty(); })) {
            ++empty;
            continue;
        } else {
            ModelView scene(studio.renderer());
            const auto draw = [&](std::optional<std::size_t> one) {
                return studio.draw(320, 320, [&](Picture3D& p) {
                    scene.set(*model);
                    ModelOptions options;
                    options.all = !one, options.geometry = one.value_or(0);
                    p.camera.yaw = 2.7f, p.camera.pitch = -0.5f;
                    p.camera.frame(ModelView::bounds(*model, options), 1);
                    scene.fill(p, *model, options);
                });
            };
            auto image = draw({});
            // A sky among them makes all others tiny, so they get pictures of their own.
            for (std::size_t g = 0; image && covered(*image) < 0.0005 && g < model->geometry.size(); ++g) {
                if (!model->geometry[g].levels.empty()) image = draw(g);
            }
            if (!image) error = image.error();
            else if (covered(*image) < 0.0005) error = "the picture is empty";
            if (image && !o.out.empty() && item.kind == Kind::Character) save_png(*image, o.out / (tools::safe_name(item.path) + ".png"));
            models += model->geometry.size();
        }
        (error.empty() ? drawn : failed)++;
        if (!error.empty()) std::cout << "FAIL " << item.path << ": " << error << '\n';
        report.push_back({{"file", item.path}, {"models", model ? model->geometry.size() : 0}, {"error", error}});
    }
    std::cout << std::format("{} files with {} models drawn, {} without any mesh, {} failed\n", drawn, models, empty, failed);
    if (!o.json.empty()) std::ofstream(o.json) << report.dump(1, ' ', false, json::error_handler_t::replace) << '\n';
    return failed ? 1 : 0;
}

int print_problems(const std::vector<Problem>& problems) {
    int errors = 0;
    for (const auto& p : problems) {
        errors += p.error;
        std::cout << (p.error ? "error: " : "warning: ") << (p.file.empty() ? "" : p.file + ": ") << p.text << '\n';
    }
    std::cout << std::format("{} errors, {} warnings\n", errors, problems.size() - std::size_t(errors));
    return errors ? 1 : 0;
}

// Small changes of a project from the command line.
int change_project(const Library& library, const Options& o) {
    using Task = Options::Task;
    auto project = Project::open(o.values[0]);
    if (!project) return fail_with(project.error());
    const auto* item = library.find(o.values[1]);
    if (!item) return fail_with(o.values[1] + " is not in the installation");
    Edit e;
    e.file = item->path;
    const auto data = library.load(*item);
    if (!data) return fail_with(data.error());
    const auto place = [&] {
        if (o.position) e.position = Vec3{(*o.position)[0], (*o.position)[1], (*o.position)[2]};
        if (o.rotation) e.rotation = normalized({(*o.rotation)[0], (*o.rotation)[1], (*o.rotation)[2], (*o.rotation)[3]});
    };
    if (o.task == Task::SetValue) {
        const auto nodes = read_xml({reinterpret_cast<const char*>(data->bytes.data()), data->bytes.size()});
        if (!nodes) return fail_with(nodes.error());
        const auto names = selectors(*nodes);
        std::vector<std::size_t> found;
        for (std::size_t i = 0; i < names.size(); ++i)
            if (names[i] == o.values[2] || names[i].ends_with(" > " + o.values[2])) found.push_back(i);
        if (found.size() != 1) return fail_with(std::format("{} elements are called {}", found.size(), o.values[2]));
        e.kind = EditKind::XmlValue;
        e.element = names[found[0]], e.name = o.values[3], e.value = o.values[4], e.label = readable_selector(last_part(e.element));
        for (const auto& [key, value] : (*nodes)[found[0]].attributes)
            if (key == e.name) e.before = value;
    } else if (o.task == Task::ReplaceTexture) {
        std::vector<formats::Texture> textures;
        if (item->kind == Kind::Texture) {
            if (auto t = read_texture_file(data->bytes)) textures = std::move(t->textures);
        } else if (item->kind == Kind::Character) {
            if (auto c = read_character(data->bytes)) textures = std::move(c->textures);
        }
        const auto it = std::ranges::find_if(textures, [&](const auto& t) { return lower(t.name) == lower(o.values[2]); });
        if (it == textures.end()) return fail_with(e.file + " has no texture " + o.values[2]);
        const auto file = (*project)->import_file(o.values[3]);
        if (!file) return fail_with(file.error());
        e.kind = EditKind::Texture;
        e.target.id = it->id, e.label = it->name, e.value = *file;
    } else if (o.task == Task::MoveObject) {
        const auto list = read_instance_file(data->bytes);
        if (!list) return fail_with(list.error());
        const auto it = std::ranges::find_if(list->instances, [&](const Instance& i) { return lower(i.name) == lower(o.values[2]); });
        if (it == list->instances.end()) return fail_with(e.file + " has no object " + o.values[2]);
        e.kind = EditKind::Instance;
        e.target.id = it->id, e.label = it->name;
        place();
    } else {
        const auto file = (*project)->import_file(o.values[3]);
        if (!file) return fail_with(file.error());
        e.kind = EditKind::Model;
        e.name = e.label = o.values[2], e.value = *file, e.collision = o.collision;
        if (o.zoom != 1) e.scale = o.zoom;
        place();
    }
    (*project)->put(std::string(kind_name(e.kind)), e);
    if (const auto error = (*project)->save(); !error.empty()) return fail_with(error);
    return print_problems(validate(library, **project));
}
} // namespace

int run_task(const Options& o) {
    using Task = Options::Task;
    if (!o.error.empty()) {
        std::cerr << o.error << "\nTry --help.\n";
        return 2;
    }
    if (o.task == Task::Help) {
        std::cout << help_text;
        return 0;
    }
    if (o.task == Task::Version) {
        std::cout << "xmen-editor " XMN_VERSION " (" XMN_REVISION ")\n";
        return 0;
    }
    if (o.task == Task::NewProject) {
        ProjectState state;
        state.id = o.values[1], state.name = o.values[2];
        const auto made = Project::create(o.values[0], state, nullptr);
        return made ? 0 : fail_with(made.error());
    }
    const fs::path game = find_game(o);
    if (o.task == Task::Window || o.task == Task::UiShot) return run_window(o, game);
    // A mod can be checked without the game, only less closely.
    std::error_code ignored;
    if (o.task == Task::ValidateMod && !fs::exists(o.values[0] / fs::path("project.json"), ignored)) {
        const auto library = game.empty() ? fail("no game") : Library::open(game);
        if (!library) std::cout << "The game was not found, so names of files are not checked.\n";
        return print_problems(validate_mod(o.values[0], library ? library->get() : nullptr));
    }
    if (game.empty()) return fail_with("No installation of the game was found. Name its folder with --game-dir.");
    const auto library = Library::open(game);
    if (!library) return fail_with(library.error());
    std::vector<Edit> edits;
    if (!o.project.empty()) {
        const auto project = Project::open(o.project);
        if (!project) return fail_with(project.error());
        edits = (*project)->state().edits;
    }
    Overlay overlay(**library, o.project);
    overlay.set(edits);
    switch (o.task) {
    case Task::ListLevels:
        for (const auto& l : (*library)->levels()) std::cout << (l.mission < 0 ? "        " : l.mission > 27 ? "danger  " : std::format("{:<8}", l.mission + 1)) << l.name << '\n';
        return 0;
    case Task::RenderLevel: return render_level(**library, overlay, o);
    case Task::RenderModel: return render_model(**library, overlay, o);
    case Task::CheckLevels: return check_levels(**library, overlay, o);
    case Task::CheckModels: return check_models(**library, overlay, o);
    case Task::ValidateMod: {
        const auto project = Project::open(o.values[0]);
        return project ? print_problems(validate(**library, **project)) : fail_with(project.error());
    }
    case Task::ExportMod: {
        const auto project = Project::open(o.values[0]);
        if (!project) return fail_with(project.error());
        if (print_problems(validate(**library, **project))) return 1;
        const auto files = export_mod(**library, **project, o.out);
        if (!files) return fail_with(files.error());
        for (const auto& f : *files) std::cout << f << '\n';
        std::cout << "The files contain parts of your copy of the game. Use the mod yourself; share the project instead.\n";
        return 0;
    }
    default: return change_project(**library, o);
    }
}
} // namespace xmn::editor
