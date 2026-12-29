#ifndef CACAO_GLTEXTURE_H
#define CACAO_GLTEXTURE_H
#include "Texture.h"
#include "GLCommon.h"

namespace Cacao
{
    class Device;
    class GLTexture;

    class CACAO_API GLTextureView : public CacaoTextureView
    {
    public:
        GLTextureView(const Ref<Texture>& texture, const TextureViewDesc& desc, bool keepTextureAlive = true);
        static Ref<GLTextureView> Create(const Ref<Texture>& texture, const TextureViewDesc& desc,
                                         bool keepTextureAlive = true);
        Ref<Texture> GetTexture() const override;
        const TextureViewDesc& GetDesc() const override;

    private:
        Ref<GLTexture> m_texture;
        Weak<GLTexture> m_textureWeak;
        TextureViewDesc m_desc;
    };

    class CACAO_API GLTexture final : public Texture
    {
    public:
        GLTexture(const Ref<Device>& device, const TextureCreateInfo& info);
        static Ref<GLTexture> Create(const Ref<Device>& device, const TextureCreateInfo& info);
        ~GLTexture() override;

        uint32_t GetWidth() const override;
        uint32_t GetHeight() const override;
        uint32_t GetDepth() const override;
        uint32_t GetMipLevels() const override;
        uint32_t GetArrayLayers() const override;
        Format GetFormat() const override;
        TextureType GetType() const override;
        SampleCount GetSampleCount() const override;
        TextureUsageFlags GetUsage() const override;
        ResourceState GetCurrentState() const override;
        void SetCurrentState(ResourceState state){m_currentState=state;}
        Ref<CacaoTextureView> CreateView(const TextureViewDesc& desc) override;
        Ref<CacaoTextureView> GetDefaultView() override;
        void CreateDefaultViewIfNeeded() override;

        GLuint GetHandle() const { return m_texture; }
        GLenum GetTarget() const { return m_target; }

        void UploadData(const void* data, uint32_t width, uint32_t height,
                        uint32_t xOffset = 0, uint32_t yOffset = 0, uint32_t mipLevel = 0);
        void GenerateMipmaps();

    private:
        GLuint m_texture = 0;
        GLenum m_target = GL_TEXTURE_2D;
        Ref<Device> m_device;
        TextureCreateInfo m_createInfo;
        ResourceState m_currentState=ResourceState::Undefined;
        Ref<GLTextureView> m_defaultView;
    };
}

#endif
