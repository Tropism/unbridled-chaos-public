#include "kit/Module.h"

#include "core/Log.h"

#include <utility>

namespace uc {

void Module::tidy(Scene& scene) const {
    for (const ParamSpec& spec : params())
        if (spec.kind != ParamSpec::Kind::Button) scene.params[spec.id] = clamped(spec, scene.param(spec.id, spec.start));
}

bool Module::samePicture(const Scene& a, const Scene& b) const {
    for (const ParamSpec& spec : params())
        if (!spec.automatic && !spec.aboutView && spec.kind != ParamSpec::Kind::Button &&
            a.param(spec.id, spec.start) != b.param(spec.id, spec.start))
            return false;
    return true;
}

bool ModuleRegistry::add(std::unique_ptr<Module> module) {
    if (!module) return false;
    const std::string& id = module->info().id;
    if (id.empty()) {
        log::error("a module with no id was not added");
        return false;
    }
    if (find(id)) {
        log::error("module \"%s\" was not added: that id is already taken", id.c_str());
        return false;
    }
    modules_.push_back(std::move(module));
    return true;
}

Module* ModuleRegistry::find(std::string_view id) const {
    for (const auto& m : modules_)
        if (m->info().id == id) return m.get();
    return nullptr;
}

}  // namespace uc
