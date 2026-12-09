// A snake's cells, head first, in a ring buffer: O(1) for the head going in and the tail going out or back.
#pragma once

#include <vector>

namespace sbr {

class Body {
public:
    int operator[](int i) const { return buf_[(start_ + i) & mask_]; }
    int head() const { return buf_[start_]; }
    int tail() const { return buf_[(start_ + size_ - 1) & mask_]; }
    int size() const { return size_; }

    void clear() { size_ = 0; }  // a snake out of the episode has no cells
    void reset(int cell) {
        start_ = 0;
        size_ = 1;
        buf_[0] = cell;
    }
    void pushFront(int cell) {
        if (size_ == int(buf_.size())) grow();
        start_ = (start_ - 1) & mask_;
        buf_[start_] = cell;
        size_++;
    }
    int popBack() {
        size_--;
        return buf_[(start_ + size_) & mask_];
    }
    void pushBack(int cell) {
        if (size_ == int(buf_.size())) grow();
        buf_[(start_ + size_) & mask_] = cell;
        size_++;
    }
    bool contains(int cell, int from = 0) const {
        for (int i = from; i < size_; i++)
            if (buf_[(start_ + i) & mask_] == cell) return true;
        return false;
    }
    // The cells head first into out (resized to size()).
    void copyTo(std::vector<int>& out) const {
        out.resize(size_);
        for (int i = 0; i < size_; i++) out[i] = buf_[(start_ + i) & mask_];
    }

private:
    void grow() {
        std::vector<int> nb(buf_.size() * 2);
        for (int i = 0; i < size_; i++) nb[i] = buf_[(start_ + i) & mask_];
        buf_.swap(nb);
        mask_ = int(buf_.size()) - 1;
        start_ = 0;
    }
    std::vector<int> buf_ = std::vector<int>(16);
    int mask_ = 15;
    int start_ = 0;
    int size_ = 0;
};

}  // namespace sbr
