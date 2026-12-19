//
// Created by Merutilm on 11/8/26.
//

#pragma once
#include <vector>

#include "Unit.hpp"
namespace merutilm::srpc {
    template<typename Index, typename Element>
    struct Data {
        Index uncompressedSize = 0;
        std::vector<Element> compressedArray{};
        std::vector<Unit<Index>> compressor{};

    };
}
