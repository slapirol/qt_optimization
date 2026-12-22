#pragma once
#include <atomic>
#include <iostream>
#include <iomanip>
#include <sstream>
#include <vector>
#include <memory>
#include <string>
#include <cmath>
#include <random>
#include <limits>
#include <algorithm>
#include <utility>
#include <clocale>
#include <cstdlib>



static std::string num(double v) {
    std::ostringstream os;
    os << std::setprecision(10) << v;
    return os.str();
}

// ------------------------------------------------------------
// 1. Целевые функции 
// ------------------------------------------------------------
class Function {
public:
    virtual ~Function() = default;
    virtual std::string name() const = 0;

    double value(const std::vector<double>& x) const { ++evalCount_; return eval(x); }
    long long evalCount() const { return evalCount_; }
    void resetEvalCount() const { evalCount_ = 0; }

protected:
    virtual double eval(const std::vector<double>& x) const = 0;

private:
    mutable long long evalCount_ = 0;
};

class SphereFunction final : public Function {
public:
    std::string name() const override { return "Сфера"; }
protected:
    double eval(const std::vector<double>& x) const override {
        double s = 0.0;
        for (double v : x) s += v * v;
        return s;
    }
};

class QuadraticFunction final : public Function {
public:
    std::string name() const override { return "Квадратичная"; }
protected:
    double eval(const std::vector<double>& x) const override {
        static const double w[4] = { 1.0, 10.0, 100.0, 1000.0 };
        static const double c[4] = { 1.0, -1.0, 2.0, -2.0 };
        double s = 0.0;
        for (size_t i = 0; i < x.size(); ++i) {
            double d = x[i] - c[i];
            s += w[i] * d * d;
        }
        for (size_t i = 0; i + 1 < x.size(); ++i)
            s += 0.5 * x[i] * x[i + 1];
        return s;
    }
};

class RosenbrockFunction final : public Function {
public:
    std::string name() const override { return "Розенброк"; }
protected:
    double eval(const std::vector<double>& x) const override {
        double s = 0.0;
        for (size_t i = 0; i + 1 < x.size(); ++i) {
            double a = x[i + 1] - x[i] * x[i];
            double b = 1.0 - x[i];
            s += 100.0 * a * a + b * b;
        }
        return s;
    }
};


// ------------------------------------------------------------
// 2. Область определения --- "коробка" D
// ------------------------------------------------------------
struct Box {
    std::vector<double> lo, hi;

    int dim() const { return static_cast<int>(lo.size()); }

    std::vector<double> clamp(std::vector<double> x) const {
        for (int i = 0; i < dim(); ++i)
            x[i] = std::min(std::max(x[i], lo[i]), hi[i]);
        return x;
    }
    std::vector<double> center() const {
        std::vector<double> c(dim());
        for (int i = 0; i < dim(); ++i) c[i] = 0.5 * (lo[i] + hi[i]);
        return c;
    }
    // равномерная точка во всей коробке D
    std::vector<double> randomPoint(std::mt19937& rng) const {
        std::vector<double> x(dim());
        for (int i = 0; i < dim(); ++i) {
            std::uniform_real_distribution<double> d(lo[i], hi[i]);
            x[i] = d(rng);
        }
        return x;
    }
};

// ------------------------------------------------------------
// 3. Состояние итерационного процесса и критерии остановки
// ------------------------------------------------------------
struct IterationState {
    int iteration = 0;
    std::vector<double> x, xPrev;
    double f = 0.0, fPrev = 0.0;

    // --- используется случайным поиском ---
    int    improvements = 0;          // число улучшений после старта
    int    itersSinceImprovement = 0; // итераций с последнего улучшения
    double fLastImprove = 0.0;        // f в точке последнего улучшения (x_{n+j})
    double fPrevImprove = 0.0;        // f в точке предыдущего улучшения (x_n)
    double delta = 0.0;               // текущий радиус локального поиска
};

static double distance(const std::vector<double>& a, const std::vector<double>& b) {
    double s = 0.0;
    for (size_t i = 0; i < a.size(); ++i) {
        double d = a[i] - b[i];
        s += d * d;
    }
    return std::sqrt(s);
}

class StopCriterion {
public:
    virtual ~StopCriterion() = default;
    virtual bool shouldStop(const IterationState& s) const = 0;
    virtual std::string name() const = 0;
};

class MaxIterationsCriterion final : public StopCriterion {
public:
    explicit MaxIterationsCriterion(int n) : maxIter_(n) {}
    bool shouldStop(const IterationState& s) const override { return s.iteration >= maxIter_; }
    std::string name() const override { return "достигнут лимит итераций (" + std::to_string(maxIter_) + ")"; }
private:
    int maxIter_;
};

// --- критерии случайного поиска ---

// |f(x_{n+j}) - f(x_n)| < eps, где x_{n+j} — ближайшее следующее улучшение
class ImprovementDeltaCriterion final : public StopCriterion {
public:
    explicit ImprovementDeltaCriterion(double e) : eps_(e) {}
    bool shouldStop(const IterationState& s) const override {
        return s.improvements >= 1 && std::abs(s.fPrevImprove - s.fLastImprove) < eps_;
    }
    std::string name() const override {
        return "разница значений между соседними улучшениями < " + num(eps_);
    }
private:
    double eps_;
};

// Число итераций с последнего улучшения больше n_hat
class StagnationCriterion final : public StopCriterion {
public:
    explicit StagnationCriterion(int n) : nHat_(n) {}
    bool shouldStop(const IterationState& s) const override { return s.itersSinceImprovement > nHat_; }
    std::string name() const override {
        return "число итераций без улучшения превысило " + std::to_string(nHat_);
    }
private:
    int nHat_;
};

// --- критерии покоординатного спуска ---

// ||x_n - x_{n-1}|| < eps
class ArgDeltaCriterion final : public StopCriterion {
public:
    explicit ArgDeltaCriterion(double e) : eps_(e) {}
    bool shouldStop(const IterationState& s) const override {
        return s.iteration > 0 && distance(s.x, s.xPrev) < eps_;
    }
    std::string name() const override { return "||x_n - x_{n-1}|| < " + num(eps_); }
private:
    double eps_;
};

// |(f(x_n) - f(x_{n-1})) / f(x_n)| < eps
class RelativeFuncDeltaCriterion final : public StopCriterion {
public:
    explicit RelativeFuncDeltaCriterion(double e) : eps_(e) {}
    bool shouldStop(const IterationState& s) const override {
        if (s.iteration == 0) return false;
        double denom = std::max(std::abs(s.f), 1e-12);
        return std::abs(s.fPrev - s.f) / denom < eps_;
    }
    std::string name() const override {
        return "относительное изменение функции < " + num(eps_);
    }
private:
    double eps_;
};

// ------------------------------------------------------------
// 4. Методы оптимизации
// ------------------------------------------------------------
struct Step {
    std::vector<double> x;
    double f;
    int iteration;
};

// Храним только перемещения. При длинных запусках прореживаем историю,
// не меняя вычислений и всегда сохраняя начало и последнюю точку.
struct Trace {
    std::vector<Step> steps;
    int stride = 1, moves = 0;
    void record(const IterationState& s) {
        ++moves;
        if (moves % stride) return;
        steps.push_back({s.x, s.f, s.iteration + 1});
        if (steps.size() >= 32768) {
            for (size_t i=1; i<steps.size()/2; ++i)
                steps[i] = std::move(steps[2*i]);
            steps.resize(steps.size()/2);
            stride *= 2;
        }
    }
};

struct MethodParams {
    Trace* trace = nullptr;
    const std::atomic_bool* cancel = nullptr;
    // случайный поиск
    double p = 0.7;    // вероятность локальной пробы
    double delta0 = 0.5;    // начальный радиус delta
    double alpha = 0.9;    // коэффициент уменьшения delta, 0 <= alpha < 1
    unsigned seed = 42;
    // покоординатный спуск
    double lineEps = 1e-6;
};

struct OptimizationResult {
    std::vector<double> x;
    double f = 0.0;
    int iterations = 0;
    long long evaluations = 0;
    std::string stopReason;
    int improvements = 0;
    double delta = 0.0;
};

class Optimizer {
public:
    virtual ~Optimizer() = default;
    virtual std::string name() const = 0;
    virtual std::string iterationUnit() const = 0;

    OptimizationResult minimize(const Function& f, const Box& box, const std::vector<double>& x0,
        const std::vector<std::unique_ptr<StopCriterion>>& criteria,
        const MethodParams& params) const {
        f.resetEvalCount();
        std::mt19937 rng(params.seed);

        IterationState s;
        s.x = box.clamp(x0);
        s.f = f.value(s.x);
        s.xPrev = s.x;  s.fPrev = s.f;
        s.fLastImprove = s.f;
        s.fPrevImprove = s.f;
        s.delta = params.delta0;

        if (params.trace) {
            *params.trace = Trace{};
            params.trace->steps.push_back({s.x, s.f, 0});
        }
        int lastMove = 0;
        std::string reason;
        while (true) {
            if (params.cancel && params.cancel->load()) {
                reason = "остановлено пользователем";
                break;
            }
            const StopCriterion* fired = nullptr;
            for (const auto& c : criteria)
                if (c->shouldStop(s)) { fired = c.get(); break; }
            if (fired) { reason = fired->name(); break; }

            s.xPrev = s.x;
            s.fPrev = s.f;
            doIteration(f, box, s, params, rng);
            ++s.iteration;
            if (s.f < s.fPrev) lastMove = s.iteration;
        }
        if (params.trace && params.trace->steps.back().x != s.x)
            params.trace->steps.push_back({s.x, s.f, lastMove});
        return { s.x, s.f, s.iteration, f.evalCount(), reason, s.improvements, s.delta };
    }

protected:
    virtual void doIteration(const Function& f, const Box& box, IterationState& s,
        const MethodParams& p, std::mt19937& rng) const = 0;

    static double lineSearch(const Function& f, std::vector<double>& x, int i,
        double a, double b, double eps, double fCur) {
        const double g = (std::sqrt(5.0) - 1.0) / 2.0;
        const double t0 = x[i];
        double c = b - g * (b - a);
        double d = a + g * (b - a);
        x[i] = c; double fc = f.value(x);
        x[i] = d; double fd = f.value(x);
        while (b - a > eps) {
            const double oldWidth = b - a;
            if (fc <= fd) {
                b = d; d = c; fd = fc;
                c = b - g * (b - a);
                x[i] = c; fc = f.value(x);
            }
            else {
                a = c; c = d; fc = fd;
                d = a + g * (b - a);
                x[i] = d; fd = f.value(x);
            }
            if (b - a >= oldWidth) break; // предел точности
        }
        const double tBest = 0.5 * (a + b);
        x[i] = tBest;
        const double fBest = f.value(x);
        if (fBest < fCur) return fBest;
        x[i] = t0;
        return fCur;
    }
};

// ------------------------------------------------------------
// 4а. Случайный поиск
// ------------------------------------------------------------
class RandomSearchOptimizer final : public Optimizer {
public:
    std::string name() const override {
        return "Случайный поиск";
    }
    std::string iterationUnit() const override { return "итерация = одна случайная проба y_i"; }

protected:
    void doIteration(const Function& f, const Box& box, IterationState& s,
        const MethodParams& p, std::mt19937& rng) const override {
        std::uniform_real_distribution<double> u01(0.0, 1.0);
        const bool local = u01(rng) < p.p;                 // с вероятностью p --- локальная проба

        std::vector<double> y = local ? sampleLocal(s.x, s.delta, box, rng)
            : box.randomPoint(rng);
        const double fy = f.value(y);

        if (fy < s.f) {                                    // улучшение: переходим в y
            s.fPrevImprove = s.fLastImprove;
            s.fLastImprove = fy;
            ++s.improvements;
            s.itersSinceImprovement = 0;
            if (local) s.delta *= p.alpha;                 // delta_{i+1} = \alpha \cdot \delta_i
            s.x = std::move(y);
            s.f = fy;
            if (p.trace) p.trace->record(s);
        }
        else                                            // иначе остаёмся в x_i
            ++s.itersSinceImprovement;
        
    }

private:
    // Равномерная точка в B(x, \delta) \cap D
    // Точка в шаре: направление ~ N(0, I), радиус = \delta \cdot U^(1/k).
    static std::vector<double> sampleLocal(const std::vector<double>& x, double delta, const Box& box, std::mt19937& rng) {
        if (delta <= 0.0) return x;
        const int k = box.dim();
        std::normal_distribution<double> normal(0.0, 1.0);
        std::uniform_real_distribution<double> u01(0.0, 1.0);

        for (int attempt = 0; attempt < 1000; ++attempt) {
            std::vector<double> dir(k);
            double norm = 0.0;
            for (int i = 0; i < k; ++i) { dir[i] = normal(rng); norm += dir[i] * dir[i]; }
            norm = std::sqrt(norm);
            if (norm < 1e-12) continue;

            const double r = delta * std::pow(u01(rng), 1.0 / k);
            std::vector<double> y(k);
            bool inside = true;
            for (int i = 0; i < k; ++i) {
                y[i] = x[i] + r * dir[i] / norm;
                if (y[i] < box.lo[i] || y[i] > box.hi[i]) { inside = false; break; }
            }
            if (inside) return y;
        }
        // Если шар почти целиком вне D --- глобальная проба
        return box.randomPoint(rng);
    }
};

// ------------------------------------------------------------
// 4б. Покоординатный спуск
// ------------------------------------------------------------
class DeterministicCoordinateDescent final : public Optimizer {
public:
    std::string name() const override {
        return "Покоординатный спуск";
    }
    std::string iterationUnit() const override { return "итерация = проход по всем k координатам"; }

protected:
    void doIteration(const Function& f, const Box& box, IterationState& s,
        const MethodParams& p, std::mt19937&) const override {
        for (int i = 0; i < box.dim(); ++i) {
            const double before = s.f;
            s.f = lineSearch(f, s.x, i, box.lo[i], box.hi[i], p.lineEps, s.f);
            if (p.trace && s.f < before) p.trace->record(s);
        }
    }
};


static std::unique_ptr<Function> makeFunction(int id) {
    switch (id) {
    case 1:  return std::make_unique<SphereFunction>();
    case 2:  return std::make_unique<QuadraticFunction>();
    default:  return std::make_unique<RosenbrockFunction>();
    }
}

static std::unique_ptr<Optimizer> makeOptimizer(int id) {
    if (id == 1) return std::make_unique<RandomSearchOptimizer>();
    return std::make_unique<DeterministicCoordinateDescent>();
}

