#include "core/straighten.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <map>
#include <numbers>
#include <random>
#include <stdexcept>

#include "core/color.hpp"

namespace iso {
namespace {

using std::numbers::pi;
constexpr double rad(double degrees) { return degrees * pi / 180.0; }

const std::array<double, 3> kDirections = {std::atan(0.5), -std::atan(0.5), pi / 2};

// Difference between two undirected lines, 0 to 90 degrees.
double lineGap(double a, double b) {
    double d = std::fmod(a - b + pi / 2, pi);
    if (d < 0) d += pi;
    return std::abs(d - pi / 2);
}

struct Plane {
    int w = 0, h = 0;
    std::vector<float> v;
    Plane(int width, int height)
        : w(width), h(height), v(static_cast<std::size_t>(width) * static_cast<std::size_t>(height)) {}
    float& at(int x, int y) {
        return v[static_cast<std::size_t>(y) * static_cast<std::size_t>(w) + static_cast<std::size_t>(x)];
    }
    float at(int x, int y) const {
        return v[static_cast<std::size_t>(y) * static_cast<std::size_t>(w) + static_cast<std::size_t>(x)];
    }
};

Plane blur(const Plane& in, double sigma) {
    const int r = static_cast<int>(std::ceil(sigma * 3));
    std::vector<float> k(static_cast<std::size_t>(2 * r + 1));
    float total = 0;
    for (int i = -r; i <= r; ++i)
        total += k[static_cast<std::size_t>(i + r)] =
            static_cast<float>(std::exp(-0.5 * i * i / (sigma * sigma)));
    for (float& f : k) f /= total;
    Plane mid(in.w, in.h), out(in.w, in.h);
    for (int y = 0; y < in.h; ++y)
        for (int x = 0; x < in.w; ++x) {
            float s = 0;
            for (int i = -r; i <= r; ++i)
                s += k[static_cast<std::size_t>(i + r)] * in.at(std::clamp(x + i, 0, in.w - 1), y);
            mid.at(x, y) = s;
        }
    for (int y = 0; y < in.h; ++y)
        for (int x = 0; x < in.w; ++x) {
            float s = 0;
            for (int i = -r; i <= r; ++i)
                s += k[static_cast<std::size_t>(i + r)] * mid.at(x, std::clamp(y + i, 0, in.h - 1));
            out.at(x, y) = s;
        }
    return out;
}

struct Edge {
    double x, y, angle;
};

// Points on clear, straight edges together with the direction of the edge.
std::vector<Edge> findEdges(const Image& image, std::size_t most) {
    const int w = image.width(), h = image.height();
    Plane grey(w, h);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            const Rgba p = image.at(x, y);
            grey.at(x, y) = (static_cast<float>(p.r) + p.g + p.b) / 3.0f;
        }
    grey = blur(grey, 1.2);
    Plane xx(w, h), yy(w, h), xy(w, h), strength(w, h);
    for (int y = 1; y < h - 1; ++y)
        for (int x = 1; x < w - 1; ++x) {
            const float gx = (grey.at(x + 1, y) - grey.at(x - 1, y)) / 2;
            const float gy = (grey.at(x, y + 1) - grey.at(x, y - 1)) / 2;
            xx.at(x, y) = gx * gx;
            yy.at(x, y) = gy * gy;
            xy.at(x, y) = gx * gy;
            strength.at(x, y) = std::hypot(gx, gy);
        }
    xx = blur(xx, 3);
    yy = blur(yy, 3);
    xy = blur(xy, 3);
    std::vector<float> sorted = strength.v;
    const auto cut = sorted.begin() + static_cast<std::ptrdiff_t>(sorted.size() * 9 / 10);
    std::nth_element(sorted.begin(), cut, sorted.end());
    const float least = std::max(1.0f, *cut);

    std::vector<Edge> edges;
    for (int y = 1; y < h - 1; ++y)
        for (int x = 1; x < w - 1; ++x) {
            if (strength.at(x, y) <= least) continue;
            const double a = xx.at(x, y), b = yy.at(x, y), c = xy.at(x, y);
            if (std::sqrt((a - b) * (a - b) + 4 * c * c) / (a + b + 1e-6) < 0.9) continue;
            edges.push_back({static_cast<double>(x), static_cast<double>(y),
                             0.5 * std::atan2(2 * c, a - b) + pi / 2});
        }
    // Own shuffle: std::shuffle may differ between compilers, results should not.
    std::mt19937 random(0);
    for (std::size_t i = edges.size(); i > 1; --i) std::swap(edges[i - 1], edges[random() % i]);
    if (edges.size() > most) edges.resize(most);
    return edges;
}

Rgba backgroundOf(const Image& image) {
    std::array<std::vector<std::uint8_t>, 3> c;
    const auto add = [&](int x, int y) {
        const Rgba p = image.at(x, y);
        c[0].push_back(p.r);
        c[1].push_back(p.g);
        c[2].push_back(p.b);
    };
    for (int x = 0; x < image.width(); ++x) add(x, 0);
    for (int y = 0; y < image.height(); ++y) add(0, y), add(image.width() - 1, y);
    for (auto& v : c)
        std::nth_element(v.begin(), v.begin() + static_cast<std::ptrdiff_t>(v.size() / 2), v.end());
    return {c[0][c[0].size() / 2], c[1][c[1].size() / 2], c[2][c[2].size() / 2], 255};
}

Rgba sample(const Image& image, double x, double y, Rgba background) {
    const int x0 = static_cast<int>(std::floor(x)), y0 = static_cast<int>(std::floor(y));
    const double fx = x - x0, fy = y - y0;
    double sum[3]{};
    for (int j = 0; j < 2; ++j)
        for (int i = 0; i < 2; ++i) {
            const int px = x0 + i, py = y0 + j;
            const bool inside = px >= 0 && py >= 0 && px < image.width() && py < image.height();
            const Rgba p = inside ? image.at(px, py) : background;
            const double k = (i ? fx : 1 - fx) * (j ? fy : 1 - fy);
            sum[0] += k * p.r;
            sum[1] += k * p.g;
            sum[2] += k * p.b;
        }
    const auto byte = [](double v) { return static_cast<std::uint8_t>(std::lround(v)); };
    return {byte(sum[0]), byte(sum[1]), byte(sum[2]), 255};
}

using Vec2 = std::array<double, 2>;

Vec2 minimize(const std::function<double(const Vec2&)>& f, Vec2 start) {  // Nelder-Mead
    struct Point {
        Vec2 p;
        double f;
    };
    std::array<Point, 3> s{{{start, f(start)}, {}, {}}};
    for (std::size_t i = 0; i < 2; ++i) {
        Vec2 p = start;
        p[i] += 0.08;
        s[i + 1] = {p, f(p)};
    }
    for (int round = 0; round < 200; ++round) {
        std::sort(s.begin(), s.end(), [](const Point& a, const Point& b) { return a.f < b.f; });
        if (std::abs(s[2].p[0] - s[0].p[0]) + std::abs(s[2].p[1] - s[0].p[1]) < 1e-5) break;
        const Vec2 mid{(s[0].p[0] + s[1].p[0]) / 2, (s[0].p[1] + s[1].p[1]) / 2};
        const auto at = [&](double t) {
            const Vec2 p{mid[0] + t * (s[2].p[0] - mid[0]), mid[1] + t * (s[2].p[1] - mid[1])};
            return Point{p, f(p)};
        };
        const Point reflected = at(-1);
        if (reflected.f < s[0].f) {
            const Point further = at(-2);
            s[2] = further.f < reflected.f ? further : reflected;
        } else if (reflected.f < s[1].f) {
            s[2] = reflected;
        } else {
            const Point inner = at(reflected.f < s[2].f ? -0.5 : 0.5);
            if (inner.f < std::min(reflected.f, s[2].f)) {
                s[2] = inner;
            } else {
                for (std::size_t i = 1; i < 3; ++i) {
                    for (std::size_t k = 0; k < 2; ++k) s[i].p[k] = (s[i].p[k] + s[0].p[k]) / 2;
                    s[i].f = f(s[i].p);
                }
            }
        }
    }
    return std::min_element(s.begin(), s.end(), [](auto& a, auto& b) { return a.f < b.f; })->p;
}

constexpr std::array<double, 5> kSharpen = {0.2, 0.12, 0.07, 0.04, 0.025};

}  // namespace

Image straightenGlobal(const Image& image) {
    const double w = image.width(), h = image.height(), unit = std::max(w, h) / 2;
    std::vector<Edge> upright, walls;
    for (Edge e : findEdges(image, 30000)) {
        e.x = (e.x - w / 2) / unit;
        e.y = (e.y - h / 2) / unit;
        (lineGap(e.angle, pi / 2) < rad(17) ? upright : walls).push_back(e);
    }
    if (upright.size() < 50 || walls.size() < 50) return image;

    // First lean and keystone: (x + lean*y, y) / (1 + key*y), then y' = tall*y + slope*x.
    const auto turned = [](const Edge& e, const Vec2& k, const Vec2& a) {
        const double dx = std::cos(e.angle), dy = std::sin(e.angle), z = 1 + k[1] * e.y;
        const double u = e.x + k[0] * e.y, dz = k[1] * dy;
        const double du = (dx + k[0] * dy) * z - u * dz, dv = dy * z - e.y * dz;
        return std::atan2((1 + a[0]) * dv + a[1] * du, du);
    };
    Vec2 key{}, wall{};
    for (double sigma : kSharpen)
        key = minimize(
            [&](const Vec2& k) {
                double s = 0;
                for (const Edge& e : upright) {
                    const double d = lineGap(turned(e, k, {}), pi / 2) / sigma;
                    s += std::exp(-d * d);
                }
                return -s / static_cast<double>(upright.size()) + 0.05 * (k[0] * k[0] + k[1] * k[1]);
            },
            key);
    for (double sigma : kSharpen)
        wall = minimize(
            [&](const Vec2& a) {
                double good[2]{}, near[2]{};
                for (const Edge& e : walls) {
                    const double angle = turned(e, key, a);
                    for (std::size_t i = 0; i < 2; ++i) {
                        const double d = lineGap(angle, kDirections[i]);
                        good[i] += std::exp(-d * d / (sigma * sigma));
                        near[i] += std::exp(-d * d / 0.04);
                    }
                }
                const double n = static_cast<double>(walls.size());
                return -good[0] / (0.1 * n + near[0]) - good[1] / (0.1 * n + near[1]) +
                       0.1 * (a[0] * a[0] + a[1] * a[1]);
            },
            wall);

    const auto forward = [&](double x, double y) {
        const double z = 1 + key[1] * y, u = (x + key[0] * y) / z, v = y / z;
        return Vec2{u, (1 + wall[0]) * v + wall[1] * u};
    };
    Vec2 low{1e9, 1e9}, high{-1e9, -1e9};
    for (double sx : {-w / 2 / unit, w / 2 / unit})
        for (double sy : {-h / 2 / unit, h / 2 / unit}) {
            const Vec2 p = forward(sx, sy);
            for (std::size_t i = 0; i < 2; ++i) {
                low[i] = std::min(low[i], p[i]);
                high[i] = std::max(high[i], p[i]);
            }
        }
    const double scale = 2 * unit / std::max(high[0] - low[0], high[1] - low[1]);
    Image out(static_cast<int>(std::ceil((high[0] - low[0]) * scale)),
              static_cast<int>(std::ceil((high[1] - low[1]) * scale)));
    const Rgba background = backgroundOf(image);
    for (int y = 0; y < out.height(); ++y)
        for (int x = 0; x < out.width(); ++x) {
            const double u = x / scale + low[0];
            const double v = (y / scale + low[1] - wall[1] * u) / (1 + wall[0]);
            const double sy = v / (1 - key[1] * v), sx = u * (1 + key[1] * sy) - key[0] * sy;
            out.at(x, y) = sample(image, sx * unit + w / 2, sy * unit + h / 2, background);
        }
    return out;
}

Image straightenMesh(const Image& source, const EdgeStretch& stretch) {
    constexpr int kCell = 24;
    const Rgba background = backgroundOf(source);
    // Room for the building to grow into.
    const double most = std::max({1.0, stretch.front, stretch.side, stretch.vertical});
    const int pad = 160 + static_cast<int>((most - 1) * std::max(source.width(), source.height()) / 2);
    Image image(source.width() + 2 * pad, source.height() + 2 * pad, background);
    for (int y = 0; y < source.height(); ++y)
        for (int x = 0; x < source.width(); ++x) image.at(x + pad, y + pad) = source.at(x, y);

    const std::vector<Edge> edges = findEdges(image, 40000);
    if (edges.size() < 100) return source;
    const int nx = image.width() / kCell + 2, ny = image.height() / kCell + 2, n = nx * ny;
    const auto node = [nx](int i, int j) { return static_cast<std::size_t>(j * nx + i); };
    const std::size_t nodes = static_cast<std::size_t>(n), unknowns = 2 * nodes;
    const std::array<double, 3> length = {stretch.front, stretch.side, stretch.vertical};

    // How an edge's direction depends on the four corners of its mesh cell.
    struct Link {
        std::array<std::size_t, 4> corner;
        std::array<double, 4> weight;
        std::size_t cell;
        double angle;
        long long region;
    };
    std::vector<Link> links;
    for (const Edge& e : edges) {
        const int i = static_cast<int>(e.x) / kCell, j = static_cast<int>(e.y) / kCell;
        const double u = e.x / kCell - i, v = e.y / kCell - j;
        const double tu = std::cos(e.angle) / kCell, tv = std::sin(e.angle) / kCell;
        links.push_back({{node(i, j), node(i + 1, j), node(i, j + 1), node(i + 1, j + 1)},
                         {-tu * (1 - v) - tv * (1 - u), tu * (1 - v) - tv * u,
                          -tu * v + tv * (1 - u), tu * v + tv * u},
                         node(i, j),
                         e.angle,
                         (static_cast<long long>(e.y) / 72) * 100000 + static_cast<long long>(e.x) / 72});
    }

    std::vector<double> start(unknowns), move(unknowns, 0.0);
    for (int j = 0; j < ny; ++j)
        for (int i = 0; i < nx; ++i) {
            start[node(i, j)] = i * kCell;
            start[node(i, j) + nodes] = j * kCell;
        }

    using Block = std::array<double, 64>;
    std::vector<Block> blocks;
    constexpr double kData = 400.0 * kCell * kCell, kSmooth = 100, kShape = 0.02, kHold = 1e-4;

    const auto apply = [&](const std::vector<double>& x, std::vector<double>& out) {
        for (std::size_t i = 0; i < unknowns; ++i) out[i] = kHold * x[i];
        for (int j = 0; j + 1 < ny; ++j)
            for (int i = 0; i + 1 < nx; ++i) {
                const Block& b = blocks[node(i, j)];
                const std::size_t c[8] = {node(i, j), node(i + 1, j), node(i, j + 1), node(i + 1, j + 1),
                                          node(i, j) + nodes, node(i + 1, j) + nodes,
                                          node(i, j + 1) + nodes, node(i + 1, j + 1) + nodes};
                for (std::size_t r = 0; r < 8; ++r) {
                    double s = 0;
                    for (std::size_t k = 0; k < 8; ++k) s += b[r * 8 + k] * x[c[k]];
                    out[c[r]] += s;
                }
            }
        for (std::size_t axis = 0; axis < 2; ++axis) {
            const double* p = x.data() + axis * nodes;
            double* o = out.data() + axis * nodes;
            const auto bend = [&](std::size_t a, std::size_t b, std::size_t c) {
                const double d = kSmooth * (p[a] - 2 * p[b] + p[c]);
                o[a] += d;
                o[b] -= 2 * d;
                o[c] += d;
            };
            const auto pull = [&](std::size_t a, std::size_t b) {
                const double d = kShape * (p[b] - p[a]);
                o[a] -= d;
                o[b] += d;
            };
            for (int j = 0; j < ny; ++j)
                for (int i = 0; i < nx; ++i) {
                    if (i + 2 < nx) bend(node(i, j), node(i + 1, j), node(i + 2, j));
                    if (j + 2 < ny) bend(node(i, j), node(i, j + 1), node(i, j + 2));
                    if (i + 1 < nx) pull(node(i, j), node(i + 1, j));
                    if (j + 1 < ny) pull(node(i, j), node(i, j + 1));
                    if (i + 1 < nx && j + 1 < ny) {
                        const std::size_t a = node(i, j), b = node(i + 1, j), c = node(i, j + 1),
                                          e = node(i + 1, j + 1);
                        const double d = 2 * kSmooth * (p[a] - p[b] - p[c] + p[e]);
                        o[a] += d;
                        o[b] -= d;
                        o[c] -= d;
                        o[e] += d;
                    }
                }
        }
    };

    for (double tolerance : {17., 15., 13., 11., 9., 7., 6., 5.}) {
        blocks.assign(nodes, Block{});
        std::vector<double> wanted(unknowns, 0.0);
        std::vector<std::size_t> kind(links.size());
        std::vector<double> weight(links.size());
        std::map<long long, int> crowd;
        for (std::size_t l = 0; l < links.size(); ++l) {
            double dx = 0, dy = 0;
            for (std::size_t c = 0; c < 4; ++c) {
                dx += links[l].weight[c] * (start[links[l].corner[c]] + move[links[l].corner[c]]);
                dy += links[l].weight[c] * (start[links[l].corner[c] + nodes] + move[links[l].corner[c] + nodes]);
            }
            const double angle = std::atan2(dy, dx);
            double gap = 9;
            for (std::size_t d = 0; d < 3; ++d)
                if (lineGap(angle, kDirections[d]) < gap) {
                    gap = lineGap(angle, kDirections[d]);
                    kind[l] = d;
                }
            weight[l] = gap < rad(tolerance) ? 1 / (1 + gap * gap / (rad(4) * rad(4))) : 0;
            ++crowd[links[l].region * 3 + static_cast<long long>(kind[l])];
        }
        for (std::size_t l = 0; l < links.size(); ++l) {
            if (weight[l] == 0) continue;
            const Link& link = links[l];
            // Dense areas such as windows must not outvote a single ground line.
            const double w = kData * weight[l] /
                             (crowd[link.region * 3 + static_cast<long long>(kind[l])] / 8.0 + 1);
            const double a = kDirections[kind[l]];
            const double sign = std::cos(link.angle - a) < 0 ? -1 : 1;
            const double across[2] = {-std::sin(a), std::cos(a)};
            const double along[2] = {sign * std::cos(a), sign * std::sin(a)};
            double ra[8], rl[8], offA = 0, offL = length[kind[l]];
            for (std::size_t c = 0; c < 4; ++c)
                for (std::size_t axis = 0; axis < 2; ++axis) {
                    ra[axis * 4 + c] = link.weight[c] * across[axis];
                    rl[axis * 4 + c] = link.weight[c] * along[axis];
                    const double s = start[link.corner[c] + axis * nodes];
                    offA -= ra[axis * 4 + c] * s;
                    offL -= rl[axis * 4 + c] * s;
                }
            // Keeping lengths matters less than direction, but stops the mesh from shrinking.
            constexpr double kLength = 0.0625;
            for (std::size_t r = 0; r < 8; ++r) {
                for (std::size_t k = 0; k < 8; ++k)
                    blocks[link.cell][r * 8 + k] += w * (ra[r] * ra[k] + kLength * rl[r] * rl[k]);
                wanted[link.corner[r % 4] + (r / 4) * nodes] += w * (ra[r] * offA + kLength * rl[r] * offL);
            }
        }
        // Conjugate gradient, continuing from the previous round.
        std::vector<double> r(unknowns), p, ap(unknowns);
        apply(move, ap);
        double rr = 0, scale = 0;
        for (std::size_t i = 0; i < unknowns; ++i) {
            r[i] = wanted[i] - ap[i];
            rr += r[i] * r[i];
            scale += wanted[i] * wanted[i];
        }
        p = r;
        for (int round = 0; round < 6000 && rr > 1e-12 * scale; ++round) {
            apply(p, ap);
            double pap = 0;
            for (std::size_t i = 0; i < unknowns; ++i) pap += p[i] * ap[i];
            if (pap <= 0) break;
            const double alpha = rr / pap;
            double next = 0;
            for (std::size_t i = 0; i < unknowns; ++i) {
                move[i] += alpha * p[i];
                r[i] -= alpha * ap[i];
                next += r[i] * r[i];
            }
            const double beta = next / rr;
            rr = next;
            for (std::size_t i = 0; i < unknowns; ++i) p[i] = r[i] + beta * p[i];
        }
    }

    const auto shift = [&](double x, double y) {
        const double gx = std::clamp(x / kCell, 0.0, nx - 1.001), gy = std::clamp(y / kCell, 0.0, ny - 1.001);
        const int i = static_cast<int>(gx), j = static_cast<int>(gy);
        const double u = gx - i, v = gy - j;
        Vec2 out{};
        for (std::size_t a = 0; a < 2; ++a) {
            const double* m = move.data() + a * nodes;
            out[a] = (1 - v) * ((1 - u) * m[node(i, j)] + u * m[node(i + 1, j)]) +
                     v * ((1 - u) * m[node(i, j + 1)] + u * m[node(i + 1, j + 1)]);
        }
        return out;
    };
    Image out(image.width(), image.height());
    for (int y = 0; y < out.height(); ++y) {
        double sx = 0, sy = y;
        for (int x = 0; x < out.width(); ++x) {
            // Find the source point that lands here; the neighbour is a good first guess.
            for (int k = 0; k < (x ? 12 : 60); ++k) {
                const Vec2 d = shift(sx, sy);
                const double ex = x - d[0] - sx, ey = y - d[1] - sy;
                sx += 0.6 * ex;
                sy += 0.6 * ey;
                if (std::abs(ex) + std::abs(ey) < 0.02) break;
            }
            out.at(x, y) = sample(image, sx, sy, background);
        }
    }
    return out;
}

Image straighten(const Image& image, const EdgeStretch& stretch) {
    return straightenMesh(straightenGlobal(image), stretch);
}

GroundFit measureGround(const Image& cutout) {
    std::vector<int> xs, bottom;
    for (int x = 0; x < cutout.width(); ++x)
        for (int y = cutout.height() - 1; y >= 0; --y)
            if (cutout.at(x, y).a >= 128) {
                xs.push_back(x);
                bottom.push_back(y);
                break;
            }
    GroundFit fit;
    if (xs.size() < 20) return fit;
    fit.cornerY = *std::max_element(bottom.begin(), bottom.end());
    double sum = 0;
    int count = 0;
    for (std::size_t i = 0; i < xs.size(); ++i)
        if (bottom[i] >= fit.cornerY - 1) sum += xs[i], ++count;
    fit.cornerX = static_cast<int>(std::lround(sum / count));
    fit.frontWidth = fit.cornerX - xs.front();
    fit.sideWidth = xs.back() - fit.cornerX;

    // For each slope, count how many ground pixels share one line. Doorways and steps
    // lie on other lines, so they do not disturb the result.
    const double bin = std::max(2.0, cutout.height() / 400.0);
    for (int side : {-1, 1}) {
        const double reach = 0.93 * (side < 0 ? fit.frontWidth : fit.sideWidth);
        std::size_t best = 0;
        int bestLine = 0;
        double& angle = side < 0 ? fit.left : fit.right;
        for (double degrees = 10; degrees < 45; degrees += 0.1) {
            std::map<int, std::size_t> lines;
            for (std::size_t i = 0; i < xs.size(); ++i) {
                const double away = side * (xs[i] - fit.cornerX);
                if (away < 6 || away > reach) continue;
                ++lines[static_cast<int>(std::floor((bottom[i] + std::tan(rad(degrees)) * away) / bin))];
            }
            for (const auto& [line, votes] : lines)
                if (votes > best) {
                    best = votes;
                    bestLine = line;
                    angle = degrees;
                }
        }
        // Least squares through the pixels near that line gives the exact slope.
        double n = 0, sx = 0, sy = 0, sxx = 0, sxy = 0;
        for (std::size_t i = 0; i < xs.size(); ++i) {
            const double away = side * (xs[i] - fit.cornerX);
            const double level = bottom[i] + std::tan(rad(angle)) * away;
            if (away < 6 || away > reach || std::abs(level - (bestLine + 0.5) * bin) > bin) continue;
            ++n;
            sx += away;
            sy += bottom[i];
            sxx += away * away;
            sxy += away * bottom[i];
        }
        if (n > 10 && n * sxx - sx * sx > 0)
            angle = std::atan(-(n * sxy - sx * sy) / (n * sxx - sx * sx)) * 180 / pi;
    }
    return fit;
}

namespace {

// Height of the first quarter of the front. The highest fifth is left out, so a pinnacle does
// not count, while a tower that stands a little inside the edge does.
double typicalSpan(const Image& image, int from, int width, bool isometric) {
    std::vector<double> spans;
    for (int dx = width * 2 / 100; dx <= width * 25 / 100; ++dx) {
        const int x = from + dx;
        int top = -1, low = -1;
        for (int y = 0; y < image.height(); ++y)
            if (x >= 0 && x < image.width() && image.at(x, y).a >= 128) {
                if (top < 0) top = y;
                low = y;
            }
        // In the isometric view a flat roof adds one pixel per column behind the wall.
        if (top >= 0) spans.push_back(low - top + 1 - (isometric ? dx : 0));
    }
    if (spans.empty()) return 0;
    const std::size_t at = spans.size() * 8 / 10;
    std::nth_element(spans.begin(), spans.begin() + static_cast<std::ptrdiff_t>(at), spans.end());
    return spans[at];
}

}  // namespace

double measureWallHeight(const Image& cutout, const GroundFit& ground) {
    return typicalSpan(cutout, ground.cornerX - ground.frontWidth, ground.frontWidth, true);
}

double frontViewHeight(const Image& cutout) { return typicalSpan(cutout, 0, cutout.width(), false); }

WallLight measureWallLight(const Image& cutout, const GroundFit& ground) {
    // The lower part of the walls: above it, roofs and setbacks begin.
    const int reach = std::min(ground.frontWidth, ground.sideWidth);
    const auto mean = [&](int side) {
        double sum = 0, count = 0;
        for (int d = reach / 12; d < reach * 11 / 12; ++d) {
            const int x = ground.cornerX + side * d, low = ground.cornerY - d / 2;
            for (int y = low - reach; y < low - reach / 12; ++y)
                if (x >= 0 && x < cutout.width() && y >= 0 && y < cutout.height() && cutout.at(x, y).a >= 128) {
                    sum += toOklab(cutout.at(x, y)).l;
                    ++count;
                }
        }
        return count > 0 ? sum / count : 0.0;
    };
    return {mean(-1), mean(1)};
}

Image levelGround(const Image& cutout, const GroundFit& fit) {
    const auto missing = [](double degrees) { return 0.5 - std::tan(degrees * 3.14159265358979 / 180); };
    const double left = missing(fit.left), right = missing(fit.right);
    const int pad = static_cast<int>(std::ceil(std::max(std::abs(left), std::abs(right)) * cutout.width())) + 1;
    Image out(cutout.width(), cutout.height() + 2 * pad);
    for (int x = 0; x < out.width(); ++x) {
        const double away = std::abs(x - fit.cornerX);
        const int shift = static_cast<int>(std::lround((x < fit.cornerX ? left : right) * away)) - pad;
        for (int y = 0; y < out.height(); ++y)
            if (const int from = y + shift; from >= 0 && from < cutout.height()) out.at(x, y) = cutout.at(x, from);
    }
    return out;
}

}  // namespace iso
