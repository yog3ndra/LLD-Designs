class LFUCache {
    private: 
    int minFreq;
    int capacity;
    struct Node{
        int key;
        int val;
        int freq;
    };

    std::unordered_map<int, std::list<Node> > FreqList; // freq <-> List 
    std::unordered_map<int, std::list<Node>::iterator > cache; // cache Key <-> List iterator

   void increaseFreq(std::list<Node>::iterator it) {
        int key = it->key;
        int val = it->val;
        int freq = it->freq;
        FreqList[freq].erase(it);
        if ( FreqList[freq].empty()) {
             FreqList.erase(freq);
             if (freq == minFreq) {
                minFreq++;
             }
        }
        freq++;
        FreqList[freq].push_front({key, val, freq});
        cache[key] =  FreqList[freq].begin();

    }

public:
    LFUCache(int capacity) : minFreq(0), capacity(capacity) {
        
    }
    
 
    
    int get(int key) {
        auto it = cache.find(key);
        if (it == cache.end()) {
            return -1;
        }

        increaseFreq(it->second);
        return it->second->val;
    }
    
    void put(int key, int value) {
        if (capacity == 0 ) {
            return;
        }
        auto it = cache.find(key);
        if(it != cache.end()) {
              it->second->val = value;
              increaseFreq(it->second);
              return;
        }

        if (capacity == cache.size()) {
            auto node = FreqList[minFreq].back();
            cache.erase(node.key);
            FreqList[minFreq].pop_back();
            if(FreqList[minFreq].empty()) {
                FreqList.erase(minFreq);
            }
        }
        FreqList[1].push_front({key, value, 1});
        cache[key] = FreqList[1].begin();
        minFreq = 1;
    }
};

/**
 * Your LFUCache object will be instantiated and called as such:
 * LFUCache* obj = new LFUCache(capacity);
 * int param_1 = obj->get(key);
 * obj->put(key,value);
 */
