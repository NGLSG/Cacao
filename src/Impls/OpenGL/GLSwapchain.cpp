#include "Impls/OpenGL/GLSwapchain.h"
#include "Impls/OpenGL/GLSurface.h"
#include "Impls/OpenGL/GLTexture.h"
#include "Device.h"

namespace Cacao
{
    GLSwapchain::GLSwapchain(const Ref<Device>& device,const SwapchainCreateInfo& info) : m_createInfo(info)
    {
        m_surface=std::dynamic_pointer_cast<GLSurface>(info.CompatibleSurface);
        if(!m_surface || !device || !info.Extent.width || !info.Extent.height)
            throw std::invalid_argument("OpenGL swapchain requires a surface, device and nonzero extent");
        m_surface->MakeCurrent();
        if(!m_surface->SetPresentMode(info.PresentMode))
        {
            m_createInfo.PresentMode=PresentMode::Fifo;
            if(!m_surface->SetPresentMode(PresentMode::Fifo)) throw std::runtime_error("OpenGL failed to select FIFO");
        }
        if(info.ImageArrayLayers!=1) throw std::invalid_argument("OpenGL swapchain requires one image layer");
#ifdef CACAO_GLES
        if(info.Format==Format::BGRA8_UNORM) m_createInfo.Format=Format::RGBA8_UNORM;
#endif
        m_createInfo.MinImageCount=std::max(2u,std::min(3u,info.MinImageCount));
        TextureCreateInfo ti{};
        ti.Width=info.Extent.width;ti.Height=info.Extent.height;ti.Format=m_createInfo.Format;
        ti.Usage=TextureUsageFlags::ColorAttachment;
        if(info.Usage&SwapchainUsageFlags::TransferSrc)ti.Usage|=TextureUsageFlags::TransferSrc;
        if(info.Usage&SwapchainUsageFlags::TransferDst)ti.Usage|=TextureUsageFlags::TransferDst;
        if(info.Usage&SwapchainUsageFlags::Storage)ti.Usage|=TextureUsageFlags::Storage;
        ti.InitialState=ResourceState::Present;
        for(uint32_t i=0;i<m_createInfo.MinImageCount;++i) m_backBuffers.push_back(device->CreateTexture(ti));
        glGenFramebuffers(1,&m_blitFramebuffer);
    }
    Ref<GLSwapchain> GLSwapchain::Create(const Ref<Device>& device,const SwapchainCreateInfo& info)
    { return std::make_shared<GLSwapchain>(device,info); }
    GLSwapchain::~GLSwapchain()
    {
        if(m_surface)m_surface->MakeCurrent();
        m_backBuffers.clear();
        if(m_blitFramebuffer)glDeleteFramebuffers(1,&m_blitFramebuffer);
    }
    Result GLSwapchain::Present(const Ref<Queue>&,const Ref<Synchronization>&,uint32_t)
    {
        if (!m_surface||!m_acquired) return Result::Error;
        m_surface->MakeCurrent();
        GLint oldRead=0,oldDraw=0;glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING,&oldRead);glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING,&oldDraw);
        GLboolean scissor=glIsEnabled(GL_SCISSOR_TEST);glDisable(GL_SCISSOR_TEST);
        auto tex=std::static_pointer_cast<GLTexture>(m_backBuffers[m_currentIndex]);
        glBindFramebuffer(GL_READ_FRAMEBUFFER,m_blitFramebuffer);
        glFramebufferTexture2D(GL_READ_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,tex->GetHandle(),0);
        glReadBuffer(GL_COLOR_ATTACHMENT0);
        if(glCheckFramebufferStatus(GL_READ_FRAMEBUFFER)!=GL_FRAMEBUFFER_COMPLETE) throw std::runtime_error("OpenGL swapchain read framebuffer incomplete");
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER,0);
        glBlitFramebuffer(0,0,GetExtent().width,GetExtent().height,0,GetExtent().height,GetExtent().width,0,GL_COLOR_BUFFER_BIT,GL_NEAREST);
        glBindFramebuffer(GL_READ_FRAMEBUFFER,oldRead);glBindFramebuffer(GL_DRAW_FRAMEBUFFER,oldDraw);
        if(scissor)glEnable(GL_SCISSOR_TEST);
        m_surface->SwapBuffers();
        m_acquired=false;m_currentIndex=(m_currentIndex+1)%GetImageCount();
        return Result::Success;
    }
    Result GLSwapchain::AcquireNextImage(const Ref<Synchronization>&,int,int& out)
    {
        if(m_acquired||m_backBuffers.empty())return Result::Error;
        out=static_cast<int>(m_currentIndex);m_acquired=true;return Result::Success;
    }
    uint32_t GLSwapchain::GetImageCount() const{return static_cast<uint32_t>(m_backBuffers.size());}
    Ref<Texture> GLSwapchain::GetBackBuffer(uint32_t index) const{return index<m_backBuffers.size()?m_backBuffers[index]:nullptr;}
    Extent2D GLSwapchain::GetExtent() const{return m_createInfo.Extent;}
    Format GLSwapchain::GetFormat() const{return m_createInfo.Format;}
    PresentMode GLSwapchain::GetPresentMode() const{return m_createInfo.PresentMode;}
}
