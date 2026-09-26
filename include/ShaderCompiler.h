#ifndef CACAO_CACAOSHADERCOMPILER_H
#define CACAO_CACAOSHADERCOMPILER_H
#include <slang.h>
#include "ShaderModule.h"
#include "slang-com-ptr.h"
using namespace slang;
namespace Cacao
{
    enum class BackendType;
    struct ShaderCreateInfo;
    class ShaderModule;
    class Device;
    /**
     * @brief 将 Slang 着色器编译或缓存为目标后端的 ShaderModule。
     * @brief Compiles or loads cached Slang shaders into backend ShaderModule objects.
     */
    class CACAO_API ShaderCompiler
    {
    public:
        ShaderCompiler();
        ~ShaderCompiler();
        /**
         * @brief 创建与目标后端匹配的着色器编译器。
         * @brief Creates a shader compiler matching the target backend.
         */
        static Ref<ShaderCompiler> Create(BackendType backend);
        /**
         * @brief 按目标后端初始化编译会话。
         * @brief Initializes the compilation session for a target backend.
         */
        void Initialize(BackendType backend);
        /**
         * @brief 编译着色器，或在缓存命中时直接加载。
         * @brief Compiles a shader, or loads it directly when the cache hits.
         */
        std::shared_ptr<ShaderModule> CompileOrLoad(
            const Ref<Device>& device,
            const ShaderCreateInfo& info);

        /**
         * @brief 将整个着色器文件编译为包含多个入口点的 DXIL 或 SPIR-V 库。
         * @brief Compiles an entire shader file as a DXIL or SPIR-V library with multiple entry points.
         * @details 用于必须编译为单个库的光追着色器。
         * @details Used for ray-tracing shaders that must be compiled as a single library.
         */
        std::shared_ptr<ShaderModule> CompileLibrary(
            const Ref<Device>& device,
            const std::string& sourcePath,
            const std::vector<std::string>& entryPoints);

        /**
         * @brief 设置着色器缓存目录。
         * @brief Sets the shader-cache directory.
         */
        void SetCacheDirectory(const std::filesystem::path& path);
        /**
         * @brief 清理过期的着色器缓存。
         * @brief Removes stale shader-cache entries.
         */
        void PruneCache();
        /**
         * @brief 从已链接程序提取指定阶段的反射数据。
         * @brief Extracts reflection data for a stage from a linked program.
         */
        ShaderReflectionData ExtractReflection(slang::IComponentType* linkedProgram, ShaderStage stage);

        /**
         * @brief 校验着色器反射是否与描述符布局匹配。
         * @brief Validates that shader reflection matches a descriptor layout.
         */
        static bool ValidateShaderAgainstLayout(
            const ShaderReflectionData& reflection,
            const DescriptorSetLayoutCreateInfo& layout,
            std::string& outError);

        /**
         * @brief 根据一份着色器反射生成描述符布局。
         * @brief Creates descriptor layouts from one shader reflection.
         */
        static std::vector<DescriptorSetLayoutCreateInfo> CreateLayoutsFromReflection(
            const ShaderReflectionData& reflection);

        /**
         * @brief 合并多份着色器反射并生成描述符布局。
         * @brief Merges several shader reflections and creates descriptor layouts.
         */
        static std::vector<DescriptorSetLayoutCreateInfo> CreateLayoutsFromReflection(
            const std::vector<ShaderReflectionData>& reflections);

    private:
        size_t CalculateHash(const ShaderCreateInfo& info) const;
        ShaderBlob ConvertBlob(slang::IBlob* blob);
        SlangStage ConvertShaderStageToSlang(ShaderStage stage);
        BackendType m_targetBackend;
        std::filesystem::path m_cacheDir = "shader_cache";
        Slang::ComPtr<slang::IGlobalSession> m_globalSession;
        Slang::ComPtr<slang::ISession> m_session;
    };
}
#endif 
