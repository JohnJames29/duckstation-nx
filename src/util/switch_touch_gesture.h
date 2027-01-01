// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

// Pure, host-testable Nintendo Switch touch gesture recognizer.
// Strictly separates:
//   - Tap:        finger down + lift without exceeding drag threshold or long-press time.
//                 MouseDown is NOT emitted on finger-down, so scrolling NEVER selects/clicks items!
//   - Drag/Swipe: moving >= drag_threshold permanently cancels tap & long-press for this finger,
//                 emits smooth scroll wheel deltas, and decays momentum smoothly on release.
//   - Long press: holding < drag_threshold for >= long_press_sec emits ONE long-press event
//                 (used to open contextual game options) and suppresses tap on release.
class SwitchTouchGesture
{
public:
  enum class State : std::uint8_t
  {
    Idle = 0,
    Pending,
    Dragging,
    LongPressed,
    Captured,
  };

  struct Output
  {
    bool set_mouse_pos = false;
    bool emit_mouse_down = false;
    bool emit_mouse_up = false;
    bool park_mouse = false;
    bool tap_stepped = false;
    bool tap_just_completed = false;
    float mouse_x = 0.0f;
    float mouse_y = 0.0f;

    float wheel_x = 0.0f;
    float wheel_y = 0.0f;

    bool is_dragging = false;
    float drag_dx = 0.0f;
    float drag_dy = 0.0f;
    float drag_start_x = 0.0f;
    float drag_start_y = 0.0f;

    bool is_captured = false;
    bool capture_just_started = false;
    bool capture_just_ended = false;
    float capture_x = 0.0f;
    float capture_y = 0.0f;
    float capture_start_x = 0.0f;
    float capture_start_y = 0.0f;

    bool long_press_triggered = false;
    float long_press_x = 0.0f;
    float long_press_y = 0.0f;
  };

  static constexpr double kLongPressSeconds = 0.48;
  static constexpr float kBaseDragThreshold = 14.0f;
  static constexpr float kBaseWheelUnit = 30.0f;
  static constexpr float kMomentumDecay = 6.5f;

  void Reset()
  {
    m_state = State::Idle;
    m_tap_phase = 0;
    m_finger_id = 0;
    m_start_x = m_start_y = 0.0f;
    m_last_x = m_last_y = 0.0f;
    m_down_time = 0.0;
    m_tap_x = m_tap_y = 0.0f;
    m_vel_wx = m_vel_wy = 0.0f;
    m_momentum_parking = false;
  }

  State GetState() const { return m_state; }
  bool IsDragging() const { return m_state == State::Dragging; }
  bool IsCaptured() const { return m_state == State::Captured; }

  Output Update(bool finger_down, std::uint32_t finger_id, float x, float y,
                float scale_x, float scale_y, double now_sec, float dt_sec,
                bool allow_tap_advance = true, bool hit_capture_target = false)
  {
    Output out{};
    const float sx = std::max(0.1f, scale_x);
    const float sy = std::max(0.1f, scale_y);
    const float dt = std::clamp(dt_sec, 0.001f, 0.05f);
    const float drag_thresh = kBaseDragThreshold * sy;
    const float wheel_unit_x = kBaseWheelUnit * sx;
    const float wheel_unit_y = kBaseWheelUnit * sy;

    // Advance deferred 4-phase click sequence from a completed tap at most once per rendered frame:
    //   phase 1 -> MouseDown at (tap_x, tap_y)
    //   phase 2 -> MouseUp   at (tap_x, tap_y)
    //   phase 3 -> keep mouse at (tap_x, tap_y) across the MouseUp render frame
    //   phase 4 -> park pointer off-screen
    if (m_tap_phase > 0)
    {
      if (allow_tap_advance)
      {
        out.tap_stepped = true;
        if (m_tap_phase == 1)
        {
          out.set_mouse_pos = true;
          out.emit_mouse_down = true;
          out.mouse_x = m_tap_x;
          out.mouse_y = m_tap_y;
          m_tap_phase = 2;
        }
        else if (m_tap_phase == 2)
        {
          out.set_mouse_pos = true;
          out.emit_mouse_up = true;
          out.mouse_x = m_tap_x;
          out.mouse_y = m_tap_y;
          m_tap_phase = 3;
        }
        else if (m_tap_phase == 3)
        {
          out.set_mouse_pos = true;
          out.mouse_x = m_tap_x;
          out.mouse_y = m_tap_y;
          m_tap_phase = 4;
        }
        else
        {
          out.park_mouse = true;
          m_tap_phase = 0;
        }
      }
      if (!finger_down)
        return out;
    }

    if (finger_down)
    {
      if (m_state == State::Idle)
      {
        if (hit_capture_target)
        {
          // Slider/control touch capture: claim finger immediately, zero scroll/tap/long-press.
          m_state = State::Captured;
          m_tap_phase = 0;
          m_finger_id = finger_id;
          m_start_x = m_last_x = x;
          m_start_y = m_last_y = y;
          m_down_time = now_sec;
          m_vel_wx = m_vel_wy = 0.0f;
          m_momentum_parking = false;
          out.is_captured = true;
          out.capture_just_started = true;
          out.capture_x = x;
          out.capture_y = y;
          out.capture_start_x = x;
          out.capture_start_y = y;
          out.park_mouse = true;
          return out;
        }
        // New touch: stop momentum, enter Pending (NO MouseDown emitted yet!).
        m_state = State::Pending;
        m_finger_id = finger_id;
        m_start_x = m_last_x = x;
        m_start_y = m_last_y = y;
        m_down_time = now_sec;
        m_vel_wx = m_vel_wy = 0.0f;
        m_momentum_parking = false;
        return out;
      }

      // Track original finger only
      if (finger_id != m_finger_id)
        return out;

      if (m_state == State::Captured)
      {
        m_last_x = x;
        m_last_y = y;
        out.is_captured = true;
        out.capture_x = x;
        out.capture_y = y;
        out.capture_start_x = m_start_x;
        out.capture_start_y = m_start_y;
        out.park_mouse = true;
        return out;
      }

      const float dx = x - m_last_x;
      const float dy = y - m_last_y;
      m_last_x = x;
      m_last_y = y;

      const float total_dx = x - m_start_x;
      const float total_dy = y - m_start_y;
      const float dist = std::hypot(total_dx, total_dy);

      if (m_state == State::Pending)
      {
        if (dist >= drag_thresh)
        {
          // Transition to Dragging: cancels tap & long-press permanently for this finger.
          m_state = State::Dragging;
          out.is_dragging = true;
          out.park_mouse = true;
          out.drag_dx = total_dx;
          out.drag_dy = total_dy;
          out.drag_start_x = m_start_x;
          out.drag_start_y = m_start_y;
          out.wheel_x = total_dx / wheel_unit_x;
          out.wheel_y = total_dy / wheel_unit_y;
          m_vel_wx = std::clamp(out.wheel_x / dt, -24.0f, 24.0f);
          m_vel_wy = std::clamp(out.wheel_y / dt, -24.0f, 24.0f);
          return out;
        }
        if ((now_sec - m_down_time) >= kLongPressSeconds)
        {
          m_state = State::LongPressed;
          out.long_press_triggered = true;
          out.long_press_x = m_start_x;
          out.long_press_y = m_start_y;
          out.park_mouse = true;
          return out;
        }
        return out;
      }

      if (m_state == State::Dragging)
      {
        out.is_dragging = true;
        out.drag_dx = dx;
        out.drag_dy = dy;
        out.drag_start_x = m_start_x;
        out.drag_start_y = m_start_y;
        out.wheel_x = dx / wheel_unit_x;
        out.wheel_y = dy / wheel_unit_y;
        const float inst_wx = std::clamp(out.wheel_x / dt, -28.0f, 28.0f);
        const float inst_wy = std::clamp(out.wheel_y / dt, -28.0f, 28.0f);
        m_vel_wx = m_vel_wx * 0.55f + inst_wx * 0.45f;
        m_vel_wy = m_vel_wy * 0.55f + inst_wy * 0.45f;
        return out;
      }

      // LongPressed: wait quietly for lift
      return out;
    }

    // Finger lifted
    if (m_state == State::Pending)
    {
      // Clean tap! Emit MouseDown on this frame (when allowed), MouseUp next frame, park after.
      m_tap_x = m_last_x;
      m_tap_y = m_last_y;
      m_state = State::Idle;
      out.tap_just_completed = true;
      out.mouse_x = m_tap_x;
      out.mouse_y = m_tap_y;
      if (allow_tap_advance)
      {
        out.set_mouse_pos = true;
        out.emit_mouse_down = true;
        out.tap_stepped = true;
        m_tap_phase = 2;
      }
      else
      {
        m_tap_phase = 1;
      }
      return out;
    }
    if (m_state == State::Dragging)
    {
      // End drag with smooth momentum decay; NEVER emit a click!
      m_state = State::Idle;
      if (std::abs(m_vel_wx) <= 0.08f && std::abs(m_vel_wy) <= 0.08f)
      {
        m_vel_wx = m_vel_wy = 0.0f;
        m_momentum_parking = false;
        out.park_mouse = true;
      }
      else
      {
        m_momentum_parking = true;
        out.drag_start_x = m_start_x;
        out.drag_start_y = m_start_y;
      }
      return out;
    }
    if (m_state == State::Captured)
    {
      m_state = State::Idle;
      out.capture_just_ended = true;
      out.capture_x = m_last_x;
      out.capture_y = m_last_y;
      out.capture_start_x = m_start_x;
      out.capture_start_y = m_start_y;
      out.park_mouse = true;
      return out;
    }
    if (m_state == State::LongPressed)
    {
      m_state = State::Idle;
      out.park_mouse = true;
      return out;
    }

    // Idle momentum scroll decay
    if (std::abs(m_vel_wx) > 0.08f || std::abs(m_vel_wy) > 0.08f)
    {
      out.drag_start_x = m_start_x;
      out.drag_start_y = m_start_y;
      out.wheel_x = m_vel_wx * dt;
      out.wheel_y = m_vel_wy * dt;
      const float decay = std::exp(-kMomentumDecay * dt);
      m_vel_wx *= decay;
      m_vel_wy *= decay;
      if (std::abs(m_vel_wx) <= 0.08f) m_vel_wx = 0.0f;
      if (std::abs(m_vel_wy) <= 0.08f) m_vel_wy = 0.0f;
      if (m_vel_wx == 0.0f && m_vel_wy == 0.0f && m_momentum_parking)
      {
        m_momentum_parking = false;
        out.park_mouse = true;
      }
    }
    else if (m_momentum_parking)
    {
      m_momentum_parking = false;
      out.park_mouse = true;
    }
    return out;
  }

private:
  State m_state = State::Idle;
  int m_tap_phase = 0;
  std::uint32_t m_finger_id = 0;
  float m_start_x = 0.0f;
  float m_start_y = 0.0f;
  float m_last_x = 0.0f;
  float m_last_y = 0.0f;
  double m_down_time = 0.0;
  float m_tap_x = 0.0f;
  float m_tap_y = 0.0f;
  float m_vel_wx = 0.0f;
  float m_vel_wy = 0.0f;
  bool m_momentum_parking = false;
};
