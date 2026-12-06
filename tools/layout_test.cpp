#include "Layout.h"
#include <cstdio>
#include <random>

int main()
{
    for (unsigned int s : {12345u, 777u, 2024003353u}) {
        br::Layout L = br::generateLayout(s);
        std::printf("### seed %u -> used %u\n", s, L.seed);
        br::printLayoutReport(L);
        // ASCII 预览
        const char* ramp = " .:-=+*#%@";
        for (int j = 0; j < L.H; ++j) {
            for (int i = 0; i < L.W; ++i) {
                if (!L.isOpen(i, j)) { std::printf("##"); continue; }
                float h = L.floorHeight((float(i) + 0.5f) * L.cellSize);
                int k = int((h - L.stats.minFloor) / (L.stats.maxFloor - L.stats.minFloor + 1e-6f) * 9.0f);
                k = k < 0 ? 0 : (k > 9 ? 9 : k);
                std::printf("%c ", ramp[k]);
            }
            std::printf("\n");
        }
        std::printf("\n");
    }
    return 0;
}