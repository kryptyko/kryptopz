#pragma once
#include "gui_includes.hpp"
#include "../../sdk/license/license.hpp"
#include "../../sdk/license/hwid.hpp"

inline void RenderAbout() {
    auto pos = ImGui::GetWindowPos();
    auto size = ImGui::GetWindowSize();

    ImGui::SetCursorPos({ 155, 70 });
    ImGui::BeginChild("##credits", ImVec2(280, 150), false, ImGuiWindowFlags_NoScrollbar);
    {
        ImGui::SetCursorPos({ 0, 0 });
        ImGui::TextWrapped("Kryptopz - Project Zomboid ESP/Radar");
        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();

        KryptopzLicense::LicenseResult lic = KryptopzLicense::Validate();
        ImGui::Text("Licencia: %s", KryptopzLicense::StatusToString(lic.status));

        if (lic.status == KryptopzLicense::LicenseStatus::VALID) {
            long long remaining = lic.expiryEpoch - static_cast<long long>(std::time(nullptr));
            long long days = remaining / 86400;
            long long hours = (remaining % 86400) / 3600;
            ImGui::Text("Restante: %lldd %lldh", days, hours);
        } else {
            ImGui::TextDisabled("HWID: %.16s...", KryptopzLicense::GetHWID().c_str());
        }

        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();
        ImGui::TextDisabled("DLL creada para uso personal.");
    }
    ImGui::EndChild();
}
