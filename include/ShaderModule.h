#ifndef CACAO_CACAOSHADERMODULE_H
#define CACAO_CACAOSHADERMODULE_H
#include <map>
#include "DescriptorSetLayout.h"
namespace Cacao
{
    struct ShaderBlob
    {
        std::vector<uint8_t> Data;
        size_t Hash = 0;
    };
    using ShaderDefines = std::map<std::string, std::string>;
    struct ShaderCreateInfo
    {
        std::string SourcePath;
        std::string EntryPoint = "main";
        ShaderStage Stage = ShaderStage::Vertex;
        ShaderDefines Defines;
        std::string Profile;
    };

    struct ShaderResourceBinding
    {
        uint32_t Set = 0;
        uint32_t Binding = 0;
        DescriptorType Type = DescriptorType::UniformBuffer;

        uint32_t Count = 1;
        ShaderStage StageFlags = ShaderStage::All;
        std::string Name;
    };

    struct ShaderReflectionData
    {
        std::vector<ShaderResourceBinding> ResourceBindings;
        uint32_t PushConstantSize = 0;
        ShaderStage PushConstantStages = ShaderStage::None;
    };

    /**
     * @brief 已编译的着色器阶段及其字节码。
     * @brief A compiled shader stage and its bytecode.
     */
    class CACAO_API ShaderModule : public std::enable_shared_from_this<ShaderModule>
    {
    public:
        virtual ~ShaderModule() = default;
        /**
         * @brief 返回着色器入口点名称。
         * @brief Returns the shader entry-point name.
         */
        virtual const std::string& GetEntryPoint() const = 0;
        /**
         * @brief 返回着色器阶段。
         * @brief Returns the shader stage.
         */
        virtual ShaderStage GetStage() const = 0;
        /**
         * @brief 返回完整着色器二进制块。
         * @brief Returns the complete shader binary blob.
         */
        virtual const ShaderBlob& GetBlob() const = 0;
        /**
         * @brief 返回着色器字节码视图。
         * @brief Returns a view of the shader bytecode.
         */
        virtual std::span<const uint8_t> GetBytecode() const { return {GetBlob().Data.data(), GetBlob().Data.size()}; }
        /**
         * @brief 返回反射数据；后端没有反射时返回空数据。
         * @brief Returns reflection data, or empty data when the backend has none.
         */
        virtual const ShaderReflectionData& GetReflection() const
        {
            static ShaderReflectionData empty;
            return empty;
        }
    };
}
#endif
