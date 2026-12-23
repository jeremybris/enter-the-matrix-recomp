#pragma once
// a block of bytes with a reference count, which is all the Vulkan renderer needs of ID3DBlob, and topology numbers
#include <atomic>
#include <cstddef>
#include <vector>

class ID3DBlob {
public:
    explicit ID3DBlob(size_t size) : data_(size) {}
    void* GetBufferPointer() { return data_.data(); }
    size_t GetBufferSize() const { return data_.size(); }
    unsigned long AddRef() { return ++refs_; }
    unsigned long Release() {
        const unsigned long left = --refs_;
        if (!left) delete this;
        return left;
    }

private:
    std::atomic<unsigned long> refs_{1};
    std::vector<unsigned char> data_;
};

enum D3D_PRIMITIVE_TOPOLOGY {
    D3D_PRIMITIVE_TOPOLOGY_UNDEFINED = 0,
    D3D_PRIMITIVE_TOPOLOGY_POINTLIST = 1,
    D3D_PRIMITIVE_TOPOLOGY_LINELIST = 2,
    D3D_PRIMITIVE_TOPOLOGY_LINESTRIP = 3,
    D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST = 4,
    D3D_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP = 5,
};
