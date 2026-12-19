//
// Created by Merutilm on 11/9/26.
//

#pragma once
#include "Cursor.hpp"
#include "Data.hpp"
namespace merutilm::SRPC {

    template<typename Index, typename Element>
    class DataView : public Cursor<Index> {
    protected:
        const Data<Index, Element> &data;

    public:
        explicit DataView(const Data<Index, Element> &data) : Cursor<Index>(data.compressor), data(data) {
        }


        [[nodiscard]] bool hasNext() const {
            return Cursor<Index>::originalIndex < data.uncompressedSize - 1;
        }

        // Time complexity O(1)
        [[nodiscard]] const Element &get() const { return data.compressedArray[Cursor<Index>::refIndex]; }

        // Time complexity O(log N)
        [[nodiscard]] const Element &get(Index i) const {
            return data.compressedArray[Cursor<Index>::calcRefIndexFast(i)];
        }
    };
} // namespace merutilm::SRPC
