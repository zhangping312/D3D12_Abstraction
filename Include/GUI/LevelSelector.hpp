//***************************************************************************************
// LevelSelector.hpp
// 
// ImGui-based level selection UI.
//***************************************************************************************

#pragma once

#include "Core/Prerequisites.hpp"

#ifdef HAS_IMGUI
#include <imgui.h>
#endif

namespace Framework
{
    // Forward declarations
    class Application;

    //=============================================================================
    // LevelSelector - ImGui-based level selection UI
    //=============================================================================
    class LevelSelector
    {
    public:
        LevelSelector() = default;
        ~LevelSelector() = default;

        void Initialize(Application* app);
        void Shutdown();

        void Update();
        void Render();

        bool IsVisible() const { return m_IsVisible; }
        void SetVisible(bool visible) { m_IsVisible = visible; }
        void ToggleVisible() { m_IsVisible = !m_IsVisible; }

    private:
        void RenderLevelList();
        void RenderFPSCounter();

        Application* m_App = nullptr;
        bool m_IsVisible = true;
        int32 m_SelectedIndex = -1;
    };

} // namespace Framework
