#include "spring_physics.h"

#include <cassert>
#include <cmath>

// The port's sources and what is not ported are at spring_physics.h's head.

namespace {

// The value threshold's multiplier is kSpringValueThresholdMultiplier
// (spring_physics.h).
constexpr double kThresholdMultiplier = kSpringValueThresholdMultiplier;
// SpringForce.VELOCITY_THRESHOLD_MULTIPLIER (1000.0 / 16.0, 62.5 in the 1.1.0
// class): "if it takes >= 1 frame to move the value threshold amount, then
// the velocity is a reasonable threshold" (setValueThreshold).
constexpr double kVelocityThresholdMultiplier = 1000.0 / 16.0;

struct MassState {
    double value    = 0.0;
    double velocity = 0.0;
};

// SpringForce.updateValues (the closed forms): the state `dt_s` seconds on
// from (value, velocity) on a spring resting at `final`, mass 1, by the arm
// the ratio chooses as the library's own chooses it — exactly 1 the
// critically damped arm, under 1 the underdamped one (SpringForce.init
// computes the damped frequency for a ratio in [0, 1) alone, and
// updateValues tests `mDampingRatio == 1` ahead of its underdamped else).
// The ratio is in (0, 1] by the start's check (spring_physics.h).
MassState update_values(double value, double velocity, double dt_s,
                        double final, const GuiSpringParams& p) {
    assert(p.damping_ratio > 0.0 && p.damping_ratio <= 1.0 &&
           p.stiffness > 0.0);
    const double natural_freq = std::sqrt(p.stiffness);
    const double last_displacement = value - final;
    if (p.damping_ratio == 1.0) {
        // THE CRITICALLY DAMPED ARM: coeffA the displacement, coeffB the
        // velocity plus the natural frequency times it; the displacement
        // (coeffA + coeffB·t)·e^(−ω0·t), the velocity its derivative.
        const double coeff_a = last_displacement;
        const double coeff_b = velocity + natural_freq * last_displacement;
        const double decay   = std::exp(-natural_freq * dt_s);
        const double displacement = (coeff_a + coeff_b * dt_s) * decay;
        const double current_velocity =
            (coeff_a + coeff_b * dt_s) * decay * -natural_freq +
            coeff_b * decay;
        return MassState{displacement + final, current_velocity};
    }
    const double damped_freq =
        natural_freq * std::sqrt(1.0 - p.damping_ratio * p.damping_ratio);
    const double cos_coeff = last_displacement;
    const double sin_coeff =
        (1.0 / damped_freq) *
        (p.damping_ratio * natural_freq * last_displacement + velocity);
    const double decay =
        std::exp(-p.damping_ratio * natural_freq * dt_s);
    const double displacement =
        decay * (cos_coeff * std::cos(damped_freq * dt_s) +
                 sin_coeff * std::sin(damped_freq * dt_s));
    const double current_velocity =
        displacement * -natural_freq * p.damping_ratio +
        decay * (-damped_freq * cos_coeff * std::sin(damped_freq * dt_s) +
                 damped_freq * sin_coeff * std::cos(damped_freq * dt_s));
    return MassState{displacement + final, current_velocity};
}

} // namespace

void GuiSpring::animate_to(double final, double start_value,
                           double min_visible_change) {
    if (running) {
        pending          = true;
        pending_position = final;
        return;
    }
    final_position  = final;
    value           = start_value;
    velocity        = 0.0;
    value_threshold = std::fabs(min_visible_change * kThresholdMultiplier);
    pending         = false;
    last_frame_ns   = 0;
    stepped         = false;
    running         = true;
}

void GuiSpring::start_from(double final, double start_value,
                           double start_velocity, double min_visible_change) {
    running = false;
    animate_to(final, start_value, min_visible_change);
    velocity = start_velocity;
}

GuiSpringClock GuiSpring::clock() const {
    if (!running) return GuiSpringClock{};
    return GuiSpringClock{last_frame_ns, stepped};
}

void GuiSpring::hand_over(double final, double start_value,
                          double start_velocity, double min_visible_change,
                          GuiSpringClock was) {
    start_from(final, start_value, start_velocity, min_visible_change);
    last_frame_ns = was.last_frame_ns;
    stepped       = was.last_frame_ns != 0 && was.stepped;
}

bool GuiSpring::do_frame(int64_t frame_ns, const GuiSpringParams& p) {
    if (!running) return false;
    // THE FIRST FRAME (doAnimationFrame): the time recorded, nothing moved.
    if (last_frame_ns == 0) {
        last_frame_ns = frame_ns;
        return false;
    }
    int64_t delta_ns = frame_ns - last_frame_ns;
    last_frame_ns    = frame_ns;
    stepped          = true;
    if (delta_ns < 0) delta_ns = 0;
    const double dt_s = static_cast<double>(delta_ns) / 1e9;
    // updateValueAndVelocity: a final position changed while running takes
    // half the step toward the old one and half toward the new.
    MassState s;
    if (pending) {
        s = update_values(value, velocity, dt_s / 2.0, final_position, p);
        final_position = pending_position;
        pending        = false;
        s = update_values(s.value, s.velocity, dt_s / 2.0, final_position, p);
    } else {
        s = update_values(value, velocity, dt_s, final_position, p);
    }
    value    = s.value;
    velocity = s.velocity;
    // SpringForce.isAtEquilibrium, then the landing on the final position.
    const double velocity_threshold =
        value_threshold * kVelocityThresholdMultiplier;
    if (std::fabs(velocity) < velocity_threshold &&
        std::fabs(value - final_position) < value_threshold) {
        land(final_position);
    }
    return true;
}

void GuiSpring::set_min_visible_change(double min_visible_change) {
    value_threshold = std::fabs(min_visible_change * kThresholdMultiplier);
}

void GuiSpring::commit_first_frame(int64_t commit_frame_ns) {
    if (!running || stepped || last_frame_ns == 0) return;
    if (commit_frame_ns > last_frame_ns) last_frame_ns = commit_frame_ns;
}

void GuiSpring::land(double final) {
    final_position = final;
    value          = final;
    velocity       = 0.0;
    pending        = false;
    running        = false;
    last_frame_ns  = 0;
    stepped        = false;
}
