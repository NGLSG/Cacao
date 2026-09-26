#ifndef CACAO_CACAOPIPELINELAYOUT_H
#define CACAO_CACAOPIPELINELAYOUT_H
#include "PipelineDefs.h"
#include <memory>
#include <vector>
namespace Cacao
{
    class DescriptorSetLayout;
    struct PipelineLayoutCreateInfo
    {
        std::vector<Ref<DescriptorSetLayout>> SetLayouts;
        std::vector<PushConstantRange> PushConstantRanges;
    };
    /**
     * @brief 管线可访问的描述符集和推送常量布局。
     * @brief The descriptor-set and push-constant layout accessible to a pipeline.
     */
    class CACAO_API PipelineLayout : public std::enable_shared_from_this<PipelineLayout>
    {
    public:
        virtual ~PipelineLayout() = default;
    };
}
#endif 
