// 从正式地图生成器枚举路径。不启动图形或网络，不读写游戏存档。
#include "adventure/MapGenerator.h"
#include <algorithm>
#include <iostream>
#include <limits>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>

using namespace sts;
using Path = std::vector<int>;

static void require(bool pass, const char* reason) {
    if (!pass)
        throw std::runtime_error(reason);
}

static void collect(const Map& map, Path& path, std::set<Path>& all) {
    const auto& node = map.at(path.back());
    if (node.id == 26) {
        require(node.kind == NodeKind::Boss && path.size() == 7 && node.next.empty(), "boss");
        require(all.insert(path).second, "duplicate path");
        return;
    }
    require(!node.next.empty(), "dead end");
    for (const int next : node.next) {
        require(map.at(next).row == node.row + 1, "invalid floor");
        path.push_back(next);
        collect(map, path, all);
        path.pop_back();
    }
}

int main() {
    try {
        std::size_t low = std::numeric_limits<std::size_t>::max(), high = 0, total = 0;
        for (unsigned seed = 0; seed < 1000; ++seed) {
            const auto map = MapGenerator::generate(seed);
            const auto again = MapGenerator::generate(seed);
            for (int i = 0; i < 27; ++i) {
                const auto& a = map[i];
                const auto& b = again[i];
                require(a.id == i && b.id == i && a.row == b.row && a.lane == b.lane && a.kind == b.kind &&
                            a.next == b.next,
                        "seed mismatch");
            }
            Path path{0};
            std::set<Path> paths;
            collect(map, path, paths);
            require(paths.size() >= 5, "missing route");
            low = std::min(low, paths.size());
            high = std::max(high, paths.size());
            total += paths.size();
            if (seed == 7) {
                require(paths.count({0, 1, 6, 12, 18, 23, 26}) == 1, "journey");
                require(paths.count({0, 5, 10, 15, 20, 25, 26}) == 1, "other");
                std::cout << "seed=7 paths=" << paths.size() << '\n';
                for (const auto& p : paths) {
                    for (int id : p) {
                        std::cout << id << std::string("SFECRB").at(static_cast<int>(map[id].kind))
                                  << (id == 26 ? "\n" : " ");
                    }
                }
            }
        }
        std::cout << "seeds=0..999 min=" << low << " max=" << high << " sum=" << total << "\nPASS\n";
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
