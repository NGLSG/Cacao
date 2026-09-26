#ifndef CACAO_CACAOBUFFER_H
#define CACAO_CACAOBUFFER_H
#include <string>
namespace Cacao
{
    enum class BufferUsageFlags : uint32_t
    {
        None = 0,
        TransferSrc = 1 << 0, 
        TransferDst = 1 << 1, 
        UniformBuffer = 1 << 2, 
        StorageBuffer = 1 << 3,
        StorageBufferReadOnly = 1 << 3,
        StorageBufferReadWrite = (1 << 3) | (1 << 9),
        IndexBuffer = 1 << 4, 
        VertexBuffer = 1 << 5, 
        IndirectBuffer = 1 << 6, 
        ShaderDeviceAddress = 1 << 7, 
        AccelerationStructure = 1 << 8, 
        ShaderBindingTable = 1 << 10,
    };
    inline BufferUsageFlags operator|(BufferUsageFlags a, BufferUsageFlags b)
    {
        return static_cast<BufferUsageFlags>(static_cast<uint32_t>(a) | static_cast<uint32_t>(b));
    }
    inline bool operator &(BufferUsageFlags a, BufferUsageFlags b)
    {
        return (static_cast<uint32_t>(a) & static_cast<uint32_t>(b)) != 0;
    }
    enum class BufferMemoryUsage
    {
        GpuOnly,
        CpuToGpu,
        GpuToCpu,
        CpuOnly,
    };
    struct BufferCreateInfo
    {
        uint64_t Size = 0;
        BufferUsageFlags Usage = BufferUsageFlags::UniformBuffer;
        BufferMemoryUsage MemoryUsage = BufferMemoryUsage::CpuToGpu;
        std::string Name;
        const void* InitialData = nullptr;
    };
    /**
     * @brief GPU 缓冲区。
     * @brief A GPU buffer.
     */
    class CACAO_API Buffer
    {
    public:
        virtual ~Buffer() = default;
        /**
         * @brief 返回缓冲区字节大小。
         * @brief Returns the buffer size in bytes.
         */
        virtual uint64_t GetSize() const = 0;
        /**
         * @brief 返回创建时请求的用途标志。
         * @brief Returns the usage flags requested at creation.
         */
        virtual BufferUsageFlags GetUsage() const = 0;
        /**
         * @brief 返回 CPU 或 GPU 内存放置方式。
         * @brief Returns the requested CPU or GPU memory placement.
         */
        virtual BufferMemoryUsage GetMemoryUsage() const = 0;
        /**
         * @brief 映射缓冲区并返回 CPU 指针。
         * @brief Maps the buffer and returns its CPU pointer.
         */
        virtual void* Map() = 0;
        /**
         * @brief 解除缓冲区映射。
         * @brief Unmaps the buffer.
         */
        virtual void Unmap() = 0;
        /**
         * @brief 刷新映射范围内已修改的数据。
         * @brief Flushes modified data in the mapped range.
         */
        virtual void Flush(uint64_t offset = 0, uint64_t size = UINT64_MAX) = 0;
        /**
         * @brief 将一个对象写入已映射的缓冲区。
         * @brief Writes one object into the mapped buffer.
         */
        template <typename T>
        void Write(const T& data, uint64_t offset = 0)
        {
            void* ptr = Map();
            if (ptr)
            {
                uint8_t* bytePtr = static_cast<uint8_t*>(ptr);
                memcpy(bytePtr + offset, &data, sizeof(T));
            }
        }
        /**
         * @brief 将一组对象写入已映射的缓冲区。
         * @brief Writes a sequence of objects into the mapped buffer.
         */
        template <typename T>
        void Write(const std::vector<T>& data, uint64_t offset = 0)
        {
            void* ptr = Map();
            if (ptr)
            {
                uint8_t* bytePtr = static_cast<uint8_t*>(ptr);
                memcpy(bytePtr + offset, data.data(), data.size() * sizeof(T));
            }
        }
        /**
         * @brief 返回缓冲区的设备地址。
         * @brief Returns the buffer's device address.
         */
        virtual uint64_t GetDeviceAddress() const = 0;
    };
}
#endif 
