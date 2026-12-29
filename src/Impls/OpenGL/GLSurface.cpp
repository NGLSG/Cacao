#include "Impls/OpenGL/GLSurface.h"
#include "Impls/OpenGL/GLQueue.h"
#include "Device.h"
#include <stdexcept>

namespace Cacao
{
    GLSurface::GLSurface(const NativeWindowHandle& windowHandle)
    {
#ifdef _WIN32
        m_hwnd = static_cast<HWND>(windowHandle.hWnd);
        m_hdc = GetDC(m_hwnd);

        PIXELFORMATDESCRIPTOR pfd = {};
        pfd.nSize = sizeof(pfd);
        pfd.nVersion = 1;
        pfd.dwFlags = PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL | PFD_DOUBLEBUFFER;
        pfd.iPixelType = PFD_TYPE_RGBA;
        pfd.cColorBits = 32;
        pfd.cDepthBits = 24;
        pfd.cStencilBits = 8;

        int pixelFormat = ChoosePixelFormat(m_hdc, &pfd);
        SetPixelFormat(m_hdc, pixelFormat, &pfd);

        m_context = wglCreateContext(m_hdc);
        wglMakeCurrent(m_hdc, m_context);

        if (!gladLoadGL() || !glClipControl)
            throw std::runtime_error("Cacao desktop GL requires OpenGL 4.5 clip control");
        glClipControl(GL_UPPER_LEFT,GL_ZERO_TO_ONE);
#elif defined(__ANDROID__) && defined(CACAO_GLES)
        m_window = static_cast<ANativeWindow*>(windowHandle.aNativeWindow);
        if (!m_window)
            throw std::runtime_error("GLES surface requires an ANativeWindow");

        auto fail = [this](const char* stage) {
            const EGLint error = eglGetError();
            DestroyEgl();
            throw std::runtime_error(std::string(stage) + " failed (EGL error " +
                                     std::to_string(error) + ")");
        };

        m_display = eglGetDisplay(EGL_DEFAULT_DISPLAY);
        if (m_display == EGL_NO_DISPLAY || !eglInitialize(m_display, nullptr, nullptr))
            fail("eglInitialize");

        const EGLint configAttributes[] = {
            EGL_SURFACE_TYPE, EGL_WINDOW_BIT,
            EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT,
            EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8,
            EGL_ALPHA_SIZE, 8, EGL_NONE
        };
        EGLConfig config = nullptr;
        EGLint configCount = 0;
        if (!eglChooseConfig(m_display, configAttributes, &config, 1, &configCount) || configCount < 1)
            fail("eglChooseConfig for ES3 window");
        eglGetConfigAttrib(m_display, config, EGL_MIN_SWAP_INTERVAL, &m_minSwapInterval);
        eglGetConfigAttrib(m_display, config, EGL_MAX_SWAP_INTERVAL, &m_maxSwapInterval);
        EGLint visualId = 0;
        eglGetConfigAttrib(m_display, config, EGL_NATIVE_VISUAL_ID, &visualId);
        if (ANativeWindow_setBuffersGeometry(m_window, 0, 0, visualId) != 0)
            fail("ANativeWindow_setBuffersGeometry");
        m_surface = eglCreateWindowSurface(m_display, config, m_window, nullptr);
        if (m_surface == EGL_NO_SURFACE)
            fail("eglCreateWindowSurface");
        const EGLint contextAttributes[] = {EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE};
        m_context = eglCreateContext(m_display, config, EGL_NO_CONTEXT, contextAttributes);
        if (m_context == EGL_NO_CONTEXT)
            fail("eglCreateContext");
        if (!eglMakeCurrent(m_display, m_surface, m_surface, m_context))
            fail("eglMakeCurrent");
#endif
    }

    Ref<GLSurface> GLSurface::Create(const NativeWindowHandle& windowHandle)
    {
        return std::make_shared<GLSurface>(windowHandle);
    }

    GLSurface::~GLSurface()
    {
#ifdef _WIN32
        if (m_context)
        {
            wglMakeCurrent(nullptr, nullptr);
            wglDeleteContext(m_context);
        }
        if (m_hdc && m_hwnd)
            ReleaseDC(m_hwnd, m_hdc);
#elif defined(__ANDROID__) && defined(CACAO_GLES)
        DestroyEgl();
#endif
    }
#if defined(__ANDROID__) && defined(CACAO_GLES)
    void GLSurface::DestroyEgl() noexcept
    {
        if (m_display == EGL_NO_DISPLAY) return;
        eglMakeCurrent(m_display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
        if (m_context != EGL_NO_CONTEXT) eglDestroyContext(m_display, m_context);
        if (m_surface != EGL_NO_SURFACE) eglDestroySurface(m_display, m_surface);
        eglTerminate(m_display);
        m_context = EGL_NO_CONTEXT;
        m_surface = EGL_NO_SURFACE;
        m_display = EGL_NO_DISPLAY;
    }
#endif

    void GLSurface::MakeCurrent()
    {
#ifdef _WIN32
        wglMakeCurrent(m_hdc, m_context);
#elif defined(__ANDROID__) && defined(CACAO_GLES)
        if (!eglMakeCurrent(m_display, m_surface, m_surface, m_context))
            throw std::runtime_error("eglMakeCurrent failed (EGL error " +
                                     std::to_string(eglGetError()) + ")");
#endif
    }

    void GLSurface::SwapBuffers()
    {
#ifdef _WIN32
        ::SwapBuffers(m_hdc);
#elif defined(__ANDROID__) && defined(CACAO_GLES)
        if (!eglSwapBuffers(m_display, m_surface))
            throw std::runtime_error("eglSwapBuffers failed (EGL error " +
                                     std::to_string(eglGetError()) + ")");
#endif
    }

    SurfaceCapabilities GLSurface::GetCapabilities(const Ref<Adapter>&)
    {
        SurfaceCapabilities caps{};
        caps.minImageCount = 2;
        caps.maxImageCount = 3;

#ifdef _WIN32
        RECT rect;
        GetClientRect(m_hwnd, &rect);
        caps.currentExtent = {static_cast<uint32_t>(rect.right - rect.left),
                              static_cast<uint32_t>(rect.bottom - rect.top)};
#elif defined(__ANDROID__) && defined(CACAO_GLES)
        EGLint width = 0, height = 0;
        eglQuerySurface(m_display, m_surface, EGL_WIDTH, &width);
        eglQuerySurface(m_display, m_surface, EGL_HEIGHT, &height);
        caps.currentExtent = {static_cast<uint32_t>(width), static_cast<uint32_t>(height)};
#endif
        caps.minImageExtent = caps.currentExtent;
        caps.maxImageExtent = caps.currentExtent;
        return caps;
    }

    std::vector<SurfaceFormat> GLSurface::GetSupportedFormats(const Ref<Adapter>&)
    {
#ifdef CACAO_GLES
        return {{Format::RGBA8_UNORM, ColorSpace::SRGB_NONLINEAR}};
#else
        return {{Format::RGBA8_UNORM, ColorSpace::SRGB_NONLINEAR},
                {Format::BGRA8_UNORM, ColorSpace::SRGB_NONLINEAR}};
#endif
    }

    Ref<Queue> GLSurface::GetPresentQueue(const Ref<Device>& device)
    {
        return device->GetQueue(QueueType::Graphics, 0);
    }

#ifdef _WIN32
    using WglSwapInterval = BOOL (WINAPI*)(int);
    static WglSwapInterval GetSwapIntervalProc()
    {
        const auto proc = wglGetProcAddress("wglSwapIntervalEXT");
        const auto value = reinterpret_cast<intptr_t>(proc);
        return value > 3 ? reinterpret_cast<WglSwapInterval>(proc) : nullptr;
    }
#endif
    std::vector<PresentMode> GLSurface::GetSupportedPresentModes(const Ref<Adapter>&)
    {
        MakeCurrent();
#if defined(_WIN32)
        if (GetSwapIntervalProc()) return {PresentMode::Fifo, PresentMode::Immediate};
#elif defined(__ANDROID__) && defined(CACAO_GLES)
        if (m_minSwapInterval == 0 && m_maxSwapInterval >= 1) return {PresentMode::Fifo, PresentMode::Immediate};
#endif
        return {PresentMode::Fifo};
    }

    bool GLSurface::SetPresentMode(PresentMode mode)
    {
        if (mode != PresentMode::Fifo && mode != PresentMode::Immediate) return false;
        MakeCurrent();
        const int interval = mode == PresentMode::Immediate ? 0 : 1;
#ifdef _WIN32
        if (const auto setter = GetSwapIntervalProc()) return setter(interval) == TRUE;
#elif defined(__ANDROID__) && defined(CACAO_GLES)
        if (interval >= m_minSwapInterval && interval <= m_maxSwapInterval)
            return eglSwapInterval(m_display, interval) == EGL_TRUE;
#endif
        return mode == PresentMode::Fifo; // No unsynchronized mode can be promised.
    }
}
