#include "scroll_physics.h"

#include <algorithm>
#include <atomic>
#include <cmath>

// THE PORTS' BODIES (the head of scroll_physics.h names the sources and the
// rule that every quantity is evaluated at a time it is handed). Each
// constant carries the framework's own name; none is tuned here.

namespace {

// ---------------------------------------------------------------------------
// OverScroller.java, SplineOverScroller: the fling's spline.
// ---------------------------------------------------------------------------
constexpr float kInflexion    = 0.35f;  // INFLEXION, "Tension lines cross at (INFLEXION, 1)"
constexpr float kStartTension = 0.5f;   // START_TENSION
constexpr float kEndTension   = 1.0f;   // END_TENSION
constexpr float kP1 = kStartTension * kInflexion;                // P1
constexpr float kP2 = 1.0f - kEndTension * (1.0f - kInflexion);  // P2
constexpr int   kSplineSamples = 100;   // NB_SAMPLES

// SPLINE_POSITION, the class's static initializer line for line, in the
// float arithmetic it is written in: for each of the 100 sample times the
// bisection for the curve's parameter, then the position there; the last
// sample 1. (SPLINE_TIME, the inverse table, serves only the framework's
// clamp of a fling to a scroll range, adjustDuration; the canvas's fling is
// asked unbounded and meets its walls in the viewport's own clamp, so it is
// not held.)
struct SplineTable {
    float position[kSplineSamples + 1];
};

SplineTable build_spline_table() {
    SplineTable table{};
    float x_min = 0.0f;
    for (int i = 0; i < kSplineSamples; ++i) {
        const float alpha = static_cast<float>(i) / kSplineSamples;
        float x_max = 1.0f;
        float x = 0.0f, tx = 0.0f, coef = 0.0f;
        while (true) {
            x = x_min + (x_max - x_min) / 2.0f;
            coef = 3.0f * x * (1.0f - x);
            tx = coef * ((1.0f - x) * kP1 + x * kP2) + x * x * x;
            if (std::fabs(tx - alpha) < 1E-5) break;
            if (tx > alpha) x_max = x;
            else x_min = x;
        }
        table.position[i] =
            coef * ((1.0f - x) * kStartTension + x) + x * x * x;
    }
    table.position[kSplineSamples] = 1.0f;
    return table;
}

const SplineTable& spline_table() {
    static const SplineTable table = build_spline_table();
    return table;
}

// SplineOverScroller.update()'s SPLINE case: at the fraction `t` of the
// duration, the fraction of the distance travelled (distanceCoef) and the
// slope of the table's segment there (velocityCoef); past the last sample
// the whole distance, at rest.
struct SplineCoefs {
    double distance;
    double velocity;
};

SplineCoefs spline_coefs(double t) {
    if (t < 0.0) t = 0.0;
    const int index = static_cast<int>(kSplineSamples * t);
    if (index >= kSplineSamples) return {1.0, 0.0};
    const SplineTable& table = spline_table();
    const double t_inf = static_cast<double>(index) / kSplineSamples;
    const double t_sup = static_cast<double>(index + 1) / kSplineSamples;
    const double d_inf = table.position[index];
    const double d_sup = table.position[index + 1];
    const double velocity = (d_sup - d_inf) / (t_sup - t_inf);
    return {d_inf + (t - t_inf) * velocity, velocity};
}

// ---------------------------------------------------------------------------
// EdgeEffect.java, the stretch type.
// ---------------------------------------------------------------------------
// "The velocity threshold before the spring animation is considered settled."
constexpr double kVelocityThreshold = 0.01;         // VELOCITY_THRESHOLD
// "The speed at which we should start linearly interpolating to the
// destination": close to rest the spring's exponential tail is replaced by a
// straight run home.
constexpr double kLinearVelocityTakeOver = 200.0;   // LINEAR_VELOCITY_TAKE_OVER
// "The value threshold before the spring animation is considered close
// enough to the destination to be settled."
constexpr double kValueThreshold = 0.001;           // VALUE_THRESHOLD
// "The maximum distance at which we should start linearly interpolating to
// the destination", device px.
constexpr double kLinearDistanceTakeOver = 8.0;     // LINEAR_DISTANCE_TAKE_OVER
constexpr double kNaturalFrequency = 24.657;        // NATURAL_FREQUENCY
constexpr double kDampingRatio     = 0.98;          // DAMPING_RATIO
// "The variation of the velocity for the stretch effect when it meets the
// bound."
constexpr double kOnAbsorbVelocityAdjustment = 13.0;  // ON_ABSORB_VELOCITY_ADJUSTMENT
constexpr double kLinearStretchIntensity = 0.016;   // LINEAR_STRETCH_INTENSITY
constexpr double kExpStretchIntensity    = 0.016;   // EXP_STRETCH_INTENSITY
constexpr double kScrollDistAffectedByExpStretch = 0.33;  // SCROLL_DIST_AFFECTED_BY_EXP_STRETCH
// updateSpring: "Must have at least 1 ms difference".
constexpr double kMinSpringStepS = 0.001;

// RecyclerView.java (and HorizontalScrollView.java, the same number).
constexpr double kFlingDestretchFactor = 4.0;       // FLING_DESTRETCH_FACTOR

// Math.signum.
double signum(double v) { return v > 0.0 ? 1.0 : (v < 0.0 ? -1.0 : 0.0); }

// EdgeEffect.isAtEquilibrium: "Don't allow displacement to drop below 0. We
// don't want it stretching the opposite direction if it is flung that way.
// We also want to stop the animation as soon as it gets very close to its
// destination."
bool at_equilibrium(double distance, double velocity, double size_px) {
    const double displacement = distance * size_px;
    return displacement < 0.0 ||
           (std::fabs(velocity) < kVelocityThreshold &&
            displacement < kValueThreshold);
}

// THE SYSTEM'S ANIMATIONS (gui_set_animators_enabled's rule): written on
// the UI thread, read on the loop thread.
std::atomic<bool> g_animators_enabled{true};

} // namespace

void gui_set_animators_enabled(bool enabled) {
    g_animators_enabled.store(enabled, std::memory_order_relaxed);
}

bool gui_animators_enabled() {
    return g_animators_enabled.load(std::memory_order_relaxed);
}

// AT OR BEFORE ITS START A FLING HAS TRAVELLED NOTHING (architect
// 2026-12-09): SplineOverScroller.update() returns before it moves at zero
// elapsed time ("if (currentTime == 0) { return mDuration > 0; }", AOSP
// android-15.0.0_r1, as the external review cites it), and a lift the loop
// stamped newer than the frame's own time hands a negative one. The table's
// first sample is not 0 (the bisection stops within its tolerance, about
// 0.0000229 of the distance), so the clamp to the first sample alone would
// move a 4,000 px fling 0.09 px before its start. Positive times read the
// table as before; the velocity there is velocity_at's, the first segment's
// slope, which the caller reads only on a frame that travelled
// (step_canvas_scroll's absorb at a wall or a limit).
double GuiFlingCurve::position_at(double seconds) const {
    if (duration_s <= 0.0) return distance_px;
    if (seconds <= 0.0) return 0.0;
    return distance_px * spline_coefs(seconds / duration_s).distance;
}

// SplineOverScroller.update(): mCurrVelocity = velocityCoef * mSplineDistance
// / mSplineDuration * 1000 (its duration in ms; here in seconds).
double GuiFlingCurve::velocity_at(double seconds) const {
    if (duration_s <= 0.0) return 0.0;
    return spline_coefs(seconds / duration_s).velocity * distance_px /
           duration_s;
}

void GuiEdgeStretch::finish() {
    state    = State::Idle;
    distance = 0.0;
    velocity = 0.0;
}

// onPullDistance, then onPull's stretch arms: the new distance never under
// 0; a pull that changes nothing on an edge at rest does nothing; otherwise
// the pull is taken from the value showing ("we want to 'catch' the current
// stretch value"), held at most at 1 ("Don't allow stretch beyond 1"), the
// spring's velocity dropped, and an edge pulled back to 0 is at rest. WITH
// THE SYSTEM'S ANIMATIONS OFF it takes nothing and changes nothing
// (onPullDistance's TYPE_NONE arm).
double GuiEdgeStretch::pull_by(double delta) {
    if (!gui_animators_enabled()) return 0.0;
    const double final_distance = std::max(0.0, delta + distance);
    const double taken = final_distance - distance;
    if (taken == 0.0 && distance == 0.0) return 0.0;
    if (state != State::Pull) pull_distance = distance;
    state = State::Pull;
    pull_distance += taken;
    pull_distance = std::min(1.0, pull_distance);
    distance = std::max(0.0, pull_distance);
    velocity = 0.0;
    if (distance == 0.0) state = State::Idle;
    return taken;
}

// onRelease: only a held stretch recedes (an edge the spring already runs,
// or one at rest, is left as it is).
void GuiEdgeStretch::release(int64_t now_ns) {
    pull_distance = 0.0;
    if (state != State::Pull) return;
    state    = State::Recede;
    velocity = 0.0;
    time_ns  = now_ns;
}

// onAbsorb's stretch arm: the spring takes the fling's velocity, adjusted.
// WITH THE SYSTEM'S ANIMATIONS OFF nothing happens (onAbsorb has no arm for
// TYPE_NONE), so the fling that met the wall simply stops there.
void GuiEdgeStretch::absorb(double velocity_px_s, int64_t now_ns) {
    if (!gui_animators_enabled()) return;
    state    = State::Recede;
    velocity = velocity_px_s * kOnAbsorbVelocityAdjustment;
    time_ns  = now_ns;
}

// draw()'s stretch arm: updateSpring while receding, then the state's rest
// ("if (mState == STATE_RECEDE && mDistance == 0 && mVelocity == 0)").
// updateSpring: the closed-form step of an underdamped spring over the time
// since the last step ("We're always underdamped, so we can use only those
// equations"), in device px (the distance times the size); near rest and
// heading home, a straight run at LINEAR_VELOCITY_TAKE_OVER instead ("The
// spring will slowly reach the destination. Instead, we will interpolate
// linearly so that it arrives at its destination quicker"); a distance past
// 1 is held at 1 at rest, and one at equilibrium is 0. WITH THE SYSTEM'S
// ANIMATIONS OFF the effect is ended at rest (draw's last arm: "Animations
// have been disabled ... Just end the effect").
void GuiEdgeStretch::step(int64_t frame_ns, double size_px) {
    if (!gui_animators_enabled()) {
        finish();
        return;
    }
    if (state == State::Recede && size_px > 0.0) {
        const double delta_t =
            static_cast<double>(frame_ns - time_ns) / 1e9;
        if (delta_t >= kMinSpringStepS) {
            time_ns = frame_ns;
            if (std::fabs(velocity) <= kLinearVelocityTakeOver &&
                std::fabs(distance * size_px) < kLinearDistanceTakeOver &&
                signum(velocity) == -signum(distance)) {
                velocity = signum(velocity) * kLinearVelocityTakeOver;
                const double target = distance + (velocity * delta_t / size_px);
                if (signum(target) != signum(distance)) {
                    distance = 0.0;
                    velocity = 0.0;
                } else {
                    distance = target;
                }
            } else {
                const double damped_freq =
                    kNaturalFrequency *
                    std::sqrt(1.0 - kDampingRatio * kDampingRatio);
                const double cos_coeff = distance * size_px;
                const double sin_coeff =
                    (1.0 / damped_freq) *
                    (kDampingRatio * kNaturalFrequency * distance * size_px +
                     velocity);
                const double decay =
                    std::exp(-kDampingRatio * kNaturalFrequency * delta_t);
                const double c = std::cos(damped_freq * delta_t);
                const double s = std::sin(damped_freq * delta_t);
                const double px = decay * (cos_coeff * c + sin_coeff * s);
                const double v =
                    px * (-kNaturalFrequency) * kDampingRatio +
                    decay * (-damped_freq * cos_coeff * s +
                             damped_freq * sin_coeff * c);
                distance = px / size_px;
                velocity = v;
                if (distance > 1.0) {
                    distance = 1.0;
                    velocity = 0.0;
                }
                if (at_equilibrium(distance, velocity, size_px)) {
                    distance = 0.0;
                    velocity = 0.0;
                }
            }
        }
    }
    if (state == State::Recede && distance == 0.0 && velocity == 0.0)
        state = State::Idle;
}

// dampStretchVector: a linear term and an exponential one that saturates
// over the first third of the pull ("scalar = Math.E /
// SCROLL_DIST_AFFECTED_BY_EXP_STRETCH").
double gui_stretch_vector(double distance) {
    const double overscroll = std::clamp(distance, 0.0, 1.0);
    const double linear = kLinearStretchIntensity * overscroll;
    const double scalar = std::exp(1.0) / kScrollDistAffectedByExpStretch;
    const double expo =
        kExpStretchIntensity * (1.0 - std::exp(-overscroll * scalar));
    return linear + expo;
}

// consumeFlingInStretch. THE FRAMEWORK'S INTEGER COMPARE, SAID IN REALS: it
// rounds the consumed travel to whole px and finishes the edge where that
// differs from the travel offered, which is the case of a stretch the travel
// empties; here the same case is read off the pull itself (the pull asked
// for reaches 0), so no rounding stands between the travel and the stretch.
double gui_fling_destretch(GuiEdgeStretch& edge, double away_px,
                           double size_px) {
    if (away_px <= 0.0 || size_px <= 0.0 || edge.distance == 0.0)
        return away_px;
    const double showing = edge.distance;
    const double delta = -away_px * kFlingDestretchFactor / size_px;
    if (showing + delta > 0.0) {
        (void)edge.pull_by(delta);
        return 0.0;
    }
    edge.finish();
    return away_px - showing * size_px / kFlingDestretchFactor;
}

// shouldAbsorb: "This is flinging without the spring, so let's see if it
// will fling past the overscroll".
bool gui_stretch_absorbs_lift(const GuiEdgeStretch& edge,
                              double into_edge_px_s,
                              double fling_distance_px, double size_px) {
    if (into_edge_px_s > 0.0) return true;
    return fling_distance_px < edge.distance * size_px;
}
