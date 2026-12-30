#include "Ui.h"

#include "doctest.h"
#include "imgui.h"

// (What Dear ImGui's Direct3D code leaves behind when the graphics driver gives out before the
// first frame is shown: a texture it believes it has made, holding nothing. Found in a copy of
// Beta-0 that crashed as it closed on graphics a heavy picture had stopped.)
TEST_CASE("ui: a texture the graphics never made is taken out of the library's hands before it frees it") {
    ImGuiContext* before = ImGui::GetCurrentContext();
    ImGuiContext* context = ImGui::CreateContext();
    ImGui::SetCurrentContext(context);
    {
        void* held[2] = {nullptr, nullptr};  // (as the library's own record of one: a texture and a view of it, neither made)
        int made = 0;
        ImTextureData unmade, good, untouched;
        unmade.BackendUserData = held;
        unmade.SetTexID(ImTextureID_Invalid);
        unmade.SetStatus(ImTextureStatus_OK);
        good.BackendUserData = held;
        good.SetTexID(static_cast<ImTextureID>(reinterpret_cast<intptr_t>(&made)));
        good.SetStatus(ImTextureStatus_OK);
        ImVector<ImTextureData*>& textures = ImGui::GetPlatformIO().Textures;
        const int own = textures.Size;
        CHECK(Ui::disownUnmadeTextures() == 0);
        textures.push_back(&unmade);
        textures.push_back(&good);
        textures.push_back(&untouched);
        CHECK(Ui::disownUnmadeTextures() == 1);
        CHECK(unmade.BackendUserData == nullptr);  // the library's code now passes it over
        CHECK(good.BackendUserData == held);       // one that was made is left as it is
        CHECK(untouched.BackendUserData == nullptr);
        CHECK(Ui::disownUnmadeTextures() == 0);
        textures.resize(own);
        good.BackendUserData = nullptr;
    }
    ImGui::DestroyContext(context);
    ImGui::SetCurrentContext(before);
}
