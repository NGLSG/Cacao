#ifndef CACAO_CACAODESCRIPTORPOOL_H
#define CACAO_CACAODESCRIPTORPOOL_H
#include "DescriptorSetLayout.h"
namespace Cacao
{
    class DescriptorSet;
    struct DescriptorPoolSize
    {
        DescriptorType Type;
        uint32_t Count; 
    };
    struct DescriptorPoolCreateInfo
    {
        uint32_t MaxSets = 100; 
        std::vector<DescriptorPoolSize> PoolSizes;
    };
    /**
     * @brief 按描述符布局分配描述符集的池。
     * @brief A pool that allocates descriptor sets from descriptor layouts.
     */
    class CACAO_API DescriptorPool : public std::enable_shared_from_this<DescriptorPool>
    {
    public:
        virtual ~DescriptorPool() = default;
        /**
         * @brief 重置池并回收已分配的描述符集。
         * @brief Resets the pool and recycles its allocated descriptor sets.
         */
        virtual void Reset() = 0;
        /**
         * @brief 按布局分配一个描述符集。
         * @brief Allocates one descriptor set from a layout.
         */
        virtual Ref<DescriptorSet> AllocateDescriptorSet(
            const Ref<DescriptorSetLayout>& layout) = 0;
        /**
         * @brief AllocateDescriptorSet 的兼容别名。
         * @brief A compatibility alias for AllocateDescriptorSet.
         */
        Ref<DescriptorSet> AllocateBindingGroup(const Ref<DescriptorSetLayout>& layout)
        {
            return AllocateDescriptorSet(layout);
        }
    };

    using BindingGroupAllocator = DescriptorPool;
}
#endif 
