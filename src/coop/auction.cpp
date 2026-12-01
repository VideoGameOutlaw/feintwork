#include <algorithm>
#include <cmath>
#include <stdexcept>

#include "coop/coop.hpp"

namespace fw {
namespace {

// Composite Gauss-Legendre (8 points) on [a, b].
template <class F>
double integrate(F f, double a, double b, int panels = 64) {
  static const double x[4] = {0.1834346424956498, 0.5255324099163290, 0.7966664774136267, 0.9602898564975363};
  static const double w[4] = {0.3626837833783620, 0.3137066458778873, 0.2223810344533745, 0.1012285362903763};
  double s = 0, h = (b - a) / panels;
  for (int p = 0; p < panels; ++p) {
    double m = a + h * (p + 0.5);
    for (int k = 0; k < 4; ++k) s += w[k] * (f(m - h / 2 * x[k]) + f(m + h / 2 * x[k]));
  }
  return s * h / 2;
}
void need(int n, double shape) {
  if (n < 2 || n > 100 || !(shape > 0.05) || shape > 50) throw std::runtime_error("need 2 to 100 bidders and a shape in (0.05, 50]");
}
double cdf(double v, double k) { return std::pow(v, k); }
double pdf(double v, double k) { return k * std::pow(v, k - 1); }

}  // namespace

double first_price_bid(int n, double k, double v) {
  need(n, k);
  if (v <= 0) return 0;
  // v - integral of F(t)^(n-1) over [0, v], divided by F(v)^(n-1).
  double e = k * (n - 1);
  return v - integrate([&](double t) { return std::pow(t / v, e); }, 0, v);
}
double all_pay_bid(int n, double k, double v) {
  need(n, k);
  if (v <= 0) return 0;
  return std::pow(v, k * (n - 1)) * first_price_bid(n, k, v);
}
AuctionStats auction_revenue(int n, double k) {
  need(n, k);
  AuctionStats s{};
  // Integrate over u = F(v) so that densities with a singularity are smooth.
  auto val = [&](double u) { return std::pow(u, 1 / k); };
  s.first_price = integrate([&](double u) { return first_price_bid(n, k, val(u)) * n * std::pow(u, n - 1); }, 0, 1, 24);
  s.second_price = integrate([&](double u) { return val(u) * n * (n - 1) * std::pow(u, n - 2) * (1 - u); }, 0, 1, 256);
  s.all_pay = n * integrate([&](double u) { return all_pay_bid(n, k, val(u)); }, 0, 1, 24);
  s.closed_form = n * (n - 1) * k * k / (((n - 1) * k + 1) * (n * k + 1));
  // Virtual value v - (1 - F)/f is increasing for these distributions.
  double lo = 0, hi = 1;
  for (int i = 0; i < 200; ++i) {
    double m = (lo + hi) / 2;
    (m - (1 - cdf(m, k)) / pdf(m, k) < 0 ? lo : hi) = m;
  }
  double r = s.optimal_reserve = (lo + hi) / 2;
  s.optimal_revenue = integrate(
      [&](double v) { return (v - (1 - cdf(v, k)) / pdf(v, k)) * n * std::pow(cdf(v, k), n - 1) * pdf(v, k); }, r, 1, 256);
  return s;
}
double first_price_regret(int n, double k, int grid) {
  need(n, k);
  double worst = 0;
  for (int i = 1; i <= grid; ++i) {
    double v = double(i) / grid, b = first_price_bid(n, k, v);
    double eq = (v - b) * std::pow(cdf(v, k), n - 1);
    for (int j = 1; j <= grid; ++j) {  // imitate any other type's bid
      double t = double(j) / grid;
      worst = std::max(worst, (v - first_price_bid(n, k, t)) * std::pow(cdf(t, k), n - 1) - eq);
    }
  }
  return worst;
}

Vcg vcg(const RMat& values, int items) {
  size_t n = values.size(), full = size_t(1) << items;
  if (items < 1 || items > 8 || n < 1 || n > 8) throw std::runtime_error("between 1 and 8 items and bidders are supported");
  for (const auto& v : values) {
    if (v.size() != full) throw std::runtime_error("each bidder needs a value for all " + std::to_string(full) + " bundles");
    if (!v[0].is_zero()) throw std::runtime_error("the empty bundle must be worth 0");
  }
  // best[mask]: welfare from distributing exactly the items in mask.
  auto solve = [&](int skip, std::vector<size_t>* bundles) {
    std::vector<RVec> best(n + 1, RVec(full));
    std::vector<std::vector<size_t>> pick(n, std::vector<size_t>(full, 0));
    for (size_t i = 0; i < n; ++i)
      for (size_t m = 0; m < full; ++m) {
        best[i + 1][m] = best[i][m];
        if (int(i) == skip) continue;
        for (size_t s = m; s; s = (s - 1) & m) {
          Rat v = best[i][m ^ s] + values[i][s];
          if (v > best[i + 1][m]) {
            best[i + 1][m] = v;
            pick[i][m] = s;
          }
        }
      }
    if (bundles) {
      bundles->assign(n, 0);
      size_t m = full - 1;
      for (size_t i = n; i-- > 0;) {
        (*bundles)[i] = pick[i][m];
        m ^= pick[i][m];
      }
    }
    return best[n][full - 1];
  };
  Vcg r;
  std::vector<size_t> b;
  r.welfare = solve(-1, &b);
  r.owner.assign(size_t(items), -1);
  for (size_t i = 0; i < n; ++i) {
    for (int k = 0; k < items; ++k)
      if (b[i] >> k & 1) r.owner[size_t(k)] = int(i);
    Rat others = r.welfare - values[i][b[i]];
    Rat pay = solve(int(i), nullptr) - others;
    r.pay.push_back(pay);
    r.utility.push_back(values[i][b[i]] - pay);
  }
  return r;
}

}  // namespace fw
