#include "openminecraft/renderer/om_renderer_window.hpp"
#include "SDL3/SDL_keyboard.h"
#include "openminecraft/renderer/common/om_text_input_controller.hpp"
#include "SDL3/SDL_video.h"
#include "openminecraft/renderer/common/shader/om_renderer_shadercompiler_shaderc.hpp"
#include "openminecraft/renderer/opengl/om_renderer_layer_opengl.hpp"
#include "openminecraft/renderer/vk/om_renderer_layer_vk.hpp"
#include <memory>

namespace openminecraft::renderer
{
OMWindow::OMWindow(OMVersionRequirement requirement, OMWindowConfig config, std::string shaderPath)
    : logger("OMWindow", this)
{
    renderer::AppInfo a = {config.initialTitle, util::OMVersion(1, 0, 0, 0), "OpenMinecraft Engine",
                           util::OMVersion(1, 0, 0, 0), requirement[config.backend]};
    uint64_t additionalFlags = 0;
    switch (config.backend)
    {
    case Vulkan: {
        additionalFlags = SDL_WINDOW_VULKAN | SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY;
        break;
    }
    case OpenGL: {
        additionalFlags = SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY;
        break;
    }
    default:
        break;
    }

    window = SDL_CreateWindow(config.initialTitle.c_str(), config.initialWidth, config.initialHeight, additionalFlags);

    switch (config.backend)
    {
    case Vulkan: {
        renderer = new vk::OMRendererVk(
            a, [](std::vector<std::string> dev) -> int { return dev.size() - 1; }, window, shaderPath, config.vsync);
        renderer->compiler.install(std::make_shared<renderer::common::OMRendererShaderCompilerBackendShaderc>());
        break;
    }
    case OpenGL: {
        renderer = new opengl::OMRendererOpenGL(a, window, shaderPath);
        SDL_GL_SetSwapInterval(config.vsync);
        break;
    }
    default:
        break;
    }

    renderer->init(true);
}
void OMWindow::applyTextInputState()
{
    auto &controller = common::OMTextInputController::instance();
    const bool active = controller.isActive();

    if (active != textInputActive)
    {
        if (active)
        {
            SDL_StartTextInput(window);
        }
        else
        {
            SDL_StopTextInput(window);
        }

        textInputActive = active;
    }

    if (!active)
    {
        return;
    }

    float x = 0.0f, y = 0.0f, width = 1.0f, height = 1.0f;

    if (controller.takeArea(x, y, width, height))
    {
        SDL_Rect area{static_cast<int>(x), static_cast<int>(y), static_cast<int>(width), static_cast<int>(height)};
        SDL_SetTextInputArea(window, &area, 0);
    }
}

OMWindow::~OMWindow()
{
    delete renderer;
    SDL_DestroyWindow(window);
}
} // namespace openminecraft::renderer
