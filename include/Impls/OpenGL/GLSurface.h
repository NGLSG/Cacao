#ifndef CACAO_GLSURFACE_H
#define CACAO_GLSURFACE_H
#include "Surface.h"
#include "Instance.h"
#include "GLCommon.h"

#if defined(__ANDROID__) && defined(CACAO_GLES)
#include <EGL/egl.h>
#include <android/native_window.h>
#endif

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace Cacao
{
    class CACAO_API GLSurface final : public Surface
    {
    public:
        GLSurface(const NativeWindowHandle& windowHandle);
        static Ref<GLSurface> Create(const NativeWindowHandle& windowHandle);
        ~GLSurface() override;

        SurfaceCapabilities GetCapabilities(const Ref<Adapter>& adapter) override;
        std::vector<SurfaceFormat> GetSupportedFormats(const Ref<Adapter>& adapter) override;
        Ref<Queue> GetPresentQueue(const Ref<Device>& device) override;
        std::vector<PresentMode> GetSupportedPresentModes(const Ref<Adapter>& adapter) override;

        void MakeCurrent();
        void SwapBuffers();
        bool SetPresentMode(PresentMode mode);
        void* GetNativeHDC() const {
#ifdef _WIN32
            return m_hdc;
#else
            return nullptr;
#endif
        }

    private:
#ifdef _WIN32
        HWND m_hwnd = nullptr;
        HDC m_hdc = nullptr;
        HGLRC m_context = nullptr;
#elif defined(__ANDROID__) && defined(CACAO_GLES)
        ANativeWindow* m_window = nullptr;
        EGLDisplay m_display = EGL_NO_DISPLAY;
        EGLContext m_context = EGL_NO_CONTEXT;
        EGLSurface m_surface = EGL_NO_SURFACE;
        EGLint m_minSwapInterval = 1;
        EGLint m_maxSwapInterval = 1;
        void DestroyEgl() noexcept;
#endif
    };
}

#endif
