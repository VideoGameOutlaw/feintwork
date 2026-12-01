#include "cli/svg.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <stdexcept>

namespace fw::svg {
namespace {

std::string num(double v) {
  char b[32];
  std::snprintf(b, sizeof b, "%.2f", v);
  return b;
}
std::string esc(const std::string& s) {
  std::string o;
  for (char c : s) {
    if (c == '<') o += "&lt;";
    else if (c == '>') o += "&gt;";
    else if (c == '&') o += "&amp;";
    else if (c == '"') o += "&quot;";
    else o += c;
  }
  return o;
}
struct Canvas {
  std::string out;
  Canvas(double w, double h) {
    out = "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 " + num(w) + " " + num(h) + "\" width=\"" + num(w) + "\" height=\"" +
          num(h) + "\" font-family=\"Georgia, serif\">\n<rect width=\"100%\" height=\"100%\" fill=\"#f3ead7\"/>\n";
  }
  void line(double x1, double y1, double x2, double y2, const char* stroke = "#2b2118", double w = 1) {
    out += "<line x1=\"" + num(x1) + "\" y1=\"" + num(y1) + "\" x2=\"" + num(x2) + "\" y2=\"" + num(y2) + "\" stroke=\"" + stroke +
           "\" stroke-width=\"" + num(w) + "\"/>\n";
  }
  void path(const std::vector<std::pair<double, double>>& p, const char* stroke, double w) {
    out += "<polyline fill=\"none\" stroke=\"" + std::string(stroke) + "\" stroke-width=\"" + num(w) + "\" points=\"";
    for (auto [x, y] : p) out += num(x) + "," + num(y) + " ";
    out += "\"/>\n";
  }
  void dot(double x, double y, double r, const char* fill) {
    out += "<circle cx=\"" + num(x) + "\" cy=\"" + num(y) + "\" r=\"" + num(r) + "\" fill=\"" + fill + "\" stroke=\"#2b2118\"/>\n";
  }
  void text(double x, double y, const std::string& s, double size = 12, const char* anchor = "start") {
    out += "<text x=\"" + num(x) + "\" y=\"" + num(y) + "\" font-size=\"" + num(size) + "\" fill=\"#2b2118\" text-anchor=\"" + anchor +
           "\">" + esc(s) + "</text>\n";
  }
  std::string done() { return out + "</svg>\n"; }
};

}  // namespace

std::string convergence(const std::string& title, const std::vector<std::pair<double, double>>& pts) {
  double w = 640, h = 400, l = 70, r = 20, t = 40, b = 45;
  Canvas c(w, h);
  c.text(w / 2, 24, title, 16, "middle");
  double x0 = 1e300, x1 = 0, y0 = 1e300, y1 = 1e-300;
  for (auto [x, y] : pts)
    if (y > 0) {
      x0 = std::min(x0, x);
      x1 = std::max(x1, x);
      y0 = std::min(y0, y);
      y1 = std::max(y1, y);
    }
  if (x1 <= 0) {
    c.text(w / 2, h / 2, "exact: zero at every point", 14, "middle");
    return c.done();
  }
  double lx0 = std::log10(x0), lx1 = std::max(lx0 + 0.1, std::log10(x1));
  double ly0 = std::floor(std::log10(y0)), ly1 = std::ceil(std::log10(y1) + 1e-9);
  if (ly1 <= ly0) ly1 = ly0 + 1;
  auto X = [&](double v) { return l + (std::log10(v) - lx0) / (lx1 - lx0) * (w - l - r); };
  auto Y = [&](double v) { return h - b - (std::log10(v) - ly0) / (ly1 - ly0) * (h - t - b); };
  for (double e = ly0; e <= ly1; ++e) {
    double y = Y(std::pow(10, e));
    c.line(l, y, w - r, y, "#c9b994", 0.7);
    c.text(l - 8, y + 4, "1e" + std::to_string(int(e)), 11, "end");
  }
  for (double e = std::ceil(lx0); e <= lx1; ++e) {
    double x = X(std::pow(10, e));
    c.line(x, t, x, h - b, "#c9b994", 0.7);
    c.text(x, h - b + 18, "1e" + std::to_string(int(e)), 11, "middle");
  }
  c.line(l, h - b, w - r, h - b);
  c.line(l, t, l, h - b);
  std::vector<std::pair<double, double>> p;
  for (auto [x, y] : pts)
    if (y > 0) p.push_back({X(x), Y(y)});
  c.path(p, "#8a2b1c", 2);
  c.text((l + w - r) / 2, h - 8, "iterations", 12, "middle");
  c.text(l, t - 6, "NashConv", 11, "middle");
  return c.done();
}

std::string tree(const Game& g, const Strategy& s) {
  if (g.nodes.size() > 600) throw std::runtime_error("trees above 600 nodes are too large to draw");
  std::vector<double> x(g.nodes.size(), 0);
  std::vector<int> dep(g.nodes.size(), 0);
  double leaf = 0;
  int depth = 0;
  for (size_t n = 1; n < g.nodes.size(); ++n) {
    dep[n] = dep[size_t(g.nodes[n].parent)] + 1;
    depth = std::max(depth, dep[n]);
  }
  for (size_t n = 0; n < g.nodes.size(); ++n)
    if (g.nodes[n].count == 0) x[n] = leaf++;
  for (size_t n = g.nodes.size(); n-- > 0;) {
    const Node& nd = g.nodes[n];
    if (nd.count) x[n] = (x[size_t(g.kid(int(n), 0))] + x[size_t(g.kid(int(n), nd.count - 1))]) / 2;
  }
  double sx = std::max(g.nodes.size() < 80 ? 36.0 : 14.0, 900 / std::max(1.0, leaf)), sy = 80;
  double w = sx * leaf + 80, h = sy * depth + 110;
  Canvas c(w, h);
  c.text(16, 24, g.name, 16);
  auto X = [&](size_t n) { return 40 + x[n] * sx; };
  auto Y = [&](size_t n) { return 50 + dep[n] * sy; };
  static const char* ink[] = {"#8a2b1c", "#23476b", "#4d6b2a", "#6b4a8a", "#8a6a1c", "#2a6b66"};
  for (const auto& i : g.infos)
    for (size_t k = 1; k < i.nodes.size(); ++k) {
      size_t a = size_t(i.nodes[k - 1]), b = size_t(i.nodes[k]);
      c.out += "<path d=\"M" + num(X(a)) + " " + num(Y(a)) + " Q" + num((X(a) + X(b)) / 2) + " " + num(std::max(Y(a), Y(b)) + 16) + " " +
               num(X(b)) + " " + num(Y(b)) + "\" fill=\"none\" stroke=\"" + ink[i.player] + "\" stroke-dasharray=\"3 3\" opacity=\"0.5\"/>\n";
    }
  for (size_t n = 0; n < g.nodes.size(); ++n) {
    const Node& nd = g.nodes[n];
    for (int a = 0; a < nd.count; ++a) {
      size_t k = size_t(g.kid(int(n), a));
      double p = nd.player == kChance ? g.probd[size_t(nd.first + a)] : s[size_t(g.infos[size_t(nd.info)].offset + a)];
      c.line(X(n), Y(n), X(k), Y(k), "#2b2118", 0.4 + 2.6 * p);
      std::string lab = nd.player == kChance ? g.edge[size_t(nd.first + a)] : g.infos[size_t(nd.info)].actions[size_t(a)];
      if (g.nodes.size() < 80) {  // staggered, and on the outer side of the branch
        double t = a % 2 ? 0.62 : 0.42;
        bool left = X(k) < X(n);
        c.text(X(n) + (X(k) - X(n)) * t + (left ? -4 : 4), Y(n) + (Y(k) - Y(n)) * t + 3, lab, 10, left ? "end" : "start");
      }
    }
    if (nd.player == kTerminal) {
      if (g.nodes.size() < 200) c.text(X(n), Y(n) + 14, g.payoff(int(n), 0).str(), 9, "middle");
    } else {
      c.dot(X(n), Y(n), nd.player == kChance ? 4 : 5.5, nd.player == kChance ? "#f3ead7" : ink[nd.player]);
    }
  }
  return c.done();
}

std::string thermograph(const std::string& title, const Thermograph& t) {
  double w = 420, h = 360;
  Canvas c(w, h);
  c.text(w / 2, 24, title.size() > 48 ? title.substr(0, 45) + "..." : title, 15, "middle");
  double top = std::max(1.0, t.temperature.to_double() * 1.3 + 0.2);
  double lo = t.mean.to_double(), hi = lo;
  for (const auto* wall : {&t.left, &t.right})
    for (const auto& p : wall->pts) {
      lo = std::min(lo, p.second.to_double());
      hi = std::max(hi, p.second.to_double());
    }
  lo -= 1;
  hi += 1;
  // Larger values to the left, as is customary.
  auto X = [&](double v) { return 30 + (hi - v) / (hi - lo) * (w - 60); };
  auto Y = [&](double k) { return h - 40 - k / top * (h - 90); };
  c.line(30, Y(0), w - 30, Y(0));
  double step = hi - lo > 20 ? std::ceil((hi - lo) / 10) : 1;
  for (double v = std::ceil(lo); v <= hi; v += step) {
    c.line(X(v), Y(0), X(v), Y(0) + 5);
    c.text(X(v), Y(0) + 18, num(v).substr(0, num(v).size() - 3), 11, "middle");
  }
  auto draw = [&](const Wall& wall, const char* ink) {
    std::vector<std::pair<double, double>> p;
    for (const auto& q : wall.pts) p.push_back({X(q.second.to_double()), Y(q.first.to_double())});
    p.push_back({X(wall.at(Rat::from_double(top)).to_double()), Y(top)});
    c.path(p, ink, 2.4);
  };
  draw(t.left, "#8a2b1c");
  draw(t.right, "#23476b");
  c.text(34, 46, "mean " + t.mean.str() + ", temperature " + t.temperature.str(), 12);
  return c.done();
}

std::string best_response_2x2(const Bimatrix& g, const std::vector<Profile>& eqs) {
  if (g.m() != 2 || g.n() != 2) throw std::runtime_error("the best-response diagram needs a 2x2 game");
  double w = 380, h = 400, o = 50, z = 290;
  Canvas c(w, h);
  c.text(w / 2, 24, "Best responses", 15, "middle");
  auto X = [&](double p) { return o + p * z; };
  auto Y = [&](double q) { return 50 + (1 - q) * z; };
  c.out += "<rect x=\"" + num(o) + "\" y=\"50\" width=\"" + num(z) + "\" height=\"" + num(z) + "\" fill=\"none\" stroke=\"#2b2118\"/>\n";
  auto threshold = [](double u, double v) -> std::pair<int, double> {  // sign of u + v * t over t
    if (v == 0) return {u > 0 ? 2 : u < 0 ? -2 : 0, 0};
    return {v > 0 ? 1 : -1, -u / v};
  };
  // Row 0 is better by d(q) = d0 + (d1 - d0) q where q is column 0's weight.
  auto d = [](const Rat& r) { return r.to_double(); };
  double a1 = d(g.a[0][0] - g.a[1][0]), a0 = d(g.a[0][1] - g.a[1][1]);
  double b1 = d(g.b[0][0] - g.b[0][1]), b0 = d(g.b[1][0] - g.b[1][1]);
  auto curve = [&](std::pair<int, double> th, bool row, const char* ink) {
    std::vector<std::pair<double, double>> p;  // (own weight, other weight)
    auto [k, t] = th;
    if (k == 2) p = {{1, 0}, {1, 1}};
    else if (k == -2) p = {{0, 0}, {0, 1}};
    else if (k == 0) p = {{0, 0}, {1, 0}, {1, 1}, {0, 1}, {0, 0}};
    else if (t <= 0) p = {{k > 0 ? 1 : 0, 0}, {k > 0 ? 1 : 0, 1}};
    else if (t >= 1) p = {{k > 0 ? 0 : 1, 0}, {k > 0 ? 0 : 1, 1}};
    else p = {{k > 0 ? 0 : 1, 0}, {k > 0 ? 0 : 1, t}, {k > 0 ? 1 : 0, t}, {k > 0 ? 1 : 0, 1}};
    std::vector<std::pair<double, double>> s;
    for (auto [own, other] : p) s.push_back(row ? std::pair{X(own), Y(other)} : std::pair{X(other), Y(own)});
    c.path(s, ink, 3);
  };
  curve(threshold(a0, a1 - a0), true, "#8a2b1c");
  curve(threshold(b0, b1 - b0), false, "#23476b");
  for (const auto& e : eqs) c.dot(X(e.x[0].to_double()), Y(e.y[0].to_double()), 6, "#e0c36a");
  c.text(w / 2, h - 30, "weight on row 0", 12, "middle");
  c.text(w / 2, h - 12, "vertical: weight on column 0", 12, "middle");
  return c.done();
}

}  // namespace fw::svg
