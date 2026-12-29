#include "FieldCheck.h"
#include "kit/Words.h"

#include <memory>
#include <string>

namespace uc::modules {
void register_template(ModuleRegistry& registry);  // src/modules/_template
}

namespace {

class FakeModule final : public uc::Module {
public:
    explicit FakeModule(std::string id) : info_{std::move(id), "Fake", ""} {}
    const uc::ModuleInfo& info() const override { return info_; }
    uc::Scene defaultScene() const override { return {}; }
    uc::Drawn render(uc::RenderContext&, const uc::Scene&, const uc::Frame&) override { return uc::Drawn::Finished; }

private:
    uc::ModuleInfo info_;
};

}  // namespace

TEST_CASE("module registry: modules are kept in the order they were added and found by id") {
    uc::ModuleRegistry registry;
    CHECK(registry.add(std::make_unique<FakeModule>("b")));
    CHECK(registry.add(std::make_unique<FakeModule>("a")));
    REQUIRE(registry.modules().size() == 2);
    CHECK(registry.modules()[0]->info().id == "b");
    CHECK(registry.modules()[1]->info().id == "a");
    CHECK(registry.find("a") == registry.modules()[1].get());
    CHECK(registry.find("missing") == nullptr);
}

TEST_CASE("module registry: a duplicate, empty or null module is refused") {
    uc::ModuleRegistry registry;
    CHECK(registry.add(std::make_unique<FakeModule>("a")));
    uc::Module* first = registry.find("a");
    CHECK_FALSE(registry.add(std::make_unique<FakeModule>("a")));
    CHECK_FALSE(registry.add(std::make_unique<FakeModule>("")));
    CHECK_FALSE(registry.add(nullptr));
    CHECK(registry.modules().size() == 1);
    CHECK(registry.find("a") == first);
}

TEST_CASE("the app's modules register themselves, each with a scene of its own to open with") {
    uc::ModuleRegistry registry;
    uc::registerAllModules(registry);
    REQUIRE(registry.find("mandelbrot") != nullptr);
    for (const auto& module : registry.modules()) {
        CAPTURE(module->info().id);
        const uc::Scene scene = module->defaultScene();
        CHECK(scene.module == module->info().id);
        CHECK(scene.view.height > 0.0);
        CHECK_FALSE(module->info().title.empty());
    }
}

TEST_CASE("the template module registers itself under the id \"template\", and is not in the app") {
    uc::ModuleRegistry registry;
    uc::modules::register_template(registry);
    REQUIRE(registry.find("template") != nullptr);
    CHECK(registry.find("template")->info().title == "Template");
    CHECK(registry.find("template")->defaultScene().module == "template");

    uc::ModuleRegistry app;
    uc::registerAllModules(app);
    CHECK(app.find("template") == nullptr);
}

TEST_CASE("the template module's shader and its processor formula agree, sharp and rough") {
    Graphics graphics;
    uc::RenderContext context{graphics.gpu, graphics.shaders};
    uc::ModuleRegistry registry;
    uc::modules::register_template(registry);
    uc::Module* module = registry.find("template");
    REQUIRE(module != nullptr);
    uc::Scene scene = module->defaultScene();
    scene.view = {0.3, -0.2, 4.0};  // off-centre, so a flipped axis would show

    Agreement a = compareField(*module, context, scene, 157, 83, kSingleGrain, 0.01f);
    CHECK(a.steady == a.pixels);
    CHECK(a.highest - a.lowest > 5.0);
    CHECK(a.different == 0);
    a = compareField(*module, context, scene, 157, 83, kSingleGrain, 0.01f, 5);
    CHECK(a.different == 0);

    // Settings no sum could use are brought into range, not passed on.
    // (The smallest spacing gives values in the thousands, where single precision is good to about 0.001.)
    for (double spacing : {0.0, -3.0, 1e30}) {
        scene.params["ringSpacing"] = spacing;
        a = compareField(*module, context, scene, 64, 36, kSingleGrain, 0.5f);
        CHECK(a.steady == a.pixels);
        CHECK(a.different == 0);
        CHECK(std::isfinite(a.highest));
    }
}

TEST_CASE("declared settings: a value is brought to the nearest one the setting can have") {
    uc::ParamSpec whole;
    whole.kind = uc::ParamSpec::Kind::Whole;
    whole.lowest = 16.0;
    whole.highest = 1000.0;
    whole.start = 0.0;
    whole.automatic = true;
    CHECK(uc::clamped(whole, 0.0) == 0.0);  // automatic stays automatic
    CHECK(uc::clamped(whole, -5.0) == 0.0);
    CHECK(uc::clamped(whole, 3.0) == 16.0);
    CHECK(uc::clamped(whole, 99.6) == 100.0);
    CHECK(uc::clamped(whole, 1e9) == 1000.0);
    CHECK(uc::clamped(whole, std::nan("")) == 0.0);

    uc::ParamSpec number;
    number.lowest = 0.5;
    number.highest = 2.0;
    number.start = 1.0;
    CHECK(uc::clamped(number, 0.0) == 0.5);  // not automatic: 0 is just a number below the range
    CHECK(uc::clamped(number, 1.25) == 1.25);
    CHECK(uc::clamped(number, std::nan("")) == 1.0);

    uc::ParamSpec toggle;
    toggle.kind = uc::ParamSpec::Kind::Toggle;
    CHECK(uc::clamped(toggle, 0.4) == 0.0);
    CHECK(uc::clamped(toggle, 7.0) == 1.0);

    uc::ParamSpec choice;
    choice.kind = uc::ParamSpec::Kind::Choice;
    choice.choices = {"first", "second", "third"};
    choice.start = 1.0;
    CHECK(uc::clamped(choice, 0.0) == 0.0);
    CHECK(uc::clamped(choice, 1.4) == 1.0);  // a whole place in the list
    CHECK(uc::clamped(choice, 2.0) == 2.0);
    CHECK(uc::clamped(choice, 9.0) == 2.0);  // never past the last
    CHECK(uc::clamped(choice, -3.0) == 0.0);
    CHECK(uc::clamped(choice, std::nan("")) == 1.0);
    choice.choices.clear();
    CHECK(uc::clamped(choice, 5.0) == 0.0);  // nothing to choose from
}

TEST_CASE("declared settings: tidying a scene fills in what is missing and reins in what is out of range") {
    uc::ModuleRegistry registry;
    uc::modules::register_template(registry);
    const uc::Module* module = registry.find("template");
    REQUIRE(module != nullptr);
    uc::Scene scene;
    scene.params["ringSpacing"] = 1e9;
    scene.params["somethingElse"] = 4.0;
    module->tidy(scene);
    CHECK(scene.param("ringSpacing", 0.0) == 1000.0);
    CHECK(scene.param("somethingElse", 0.0) == 4.0);  // what the module does not declare is left alone
    scene.params.clear();
    module->tidy(scene);
    CHECK(scene.param("ringSpacing", 0.0) == 0.25);
}

TEST_CASE("declared settings: every module's opening scene agrees with what it declares") {
    uc::ModuleRegistry registry;
    uc::registerAllModules(registry);
    uc::modules::register_template(registry);
    for (const auto& module : registry.modules()) {
        CAPTURE(module->info().id);
        const uc::Scene scene = module->defaultScene();
        for (const uc::ParamSpec& spec : module->params()) {
            CAPTURE(spec.id);
            CHECK_FALSE(spec.id.empty());
            CHECK_FALSE(spec.label.empty());
            CHECK(spec.lowest < spec.highest);
            if (spec.logarithmic) CHECK(spec.lowest > 0.0);
            if (spec.kind == uc::ParamSpec::Kind::Button) {
                CHECK(scene.params.count(spec.id) == 0);  // a button is pressed, not set: nothing of it is kept
                continue;
            }
            REQUIRE(scene.params.count(spec.id) == 1);           // the scene has the setting...
            CHECK(scene.param(spec.id, -1.0) == spec.start);     // ...at its declared starting value...
            CHECK(uc::clamped(spec, spec.start) == spec.start);  // ...which is one it can have
            const double used = module->effective(scene, spec.id);
            if (!spec.automatic) CHECK(used == spec.start);
            CHECK(used >= spec.lowest);
            CHECK(used <= spec.highest);
        }
    }
}

TEST_CASE("words: a number to two figures, written out in full") {
    CHECK(uc::plainNumber(0.0000384) == "0.000038");
    CHECK(uc::plainNumber(4.66) == "4.7");
    CHECK(uc::plainNumber(271828.0) == "270,000");
    CHECK(uc::plainNumber(1234567890.0) == "1,200,000,000");
    CHECK(uc::plainNumber(0.0) == "0");
    CHECK(uc::plainNumber(-3.0) == "0");
}
