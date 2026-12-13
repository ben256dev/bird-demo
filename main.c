#include <raylib.h>
#include <math.h>

#define SCREEN_WIDTH 1024
#define SCREEN_HEIGHT 576
#define UPDATE_DT (1.0f / 60.0f)
#define MAGNITUDE(vec) sqrtf(vec.x * vec.x + vec.y * vec.y)

float fsign(float x) {
    if (x >= 0.0f)
        return 1.0f;
    return -1.0f;
}

float lerpf(float a, float b, float p) {
    return a + (b - a) * p;
}

Vector2 lerpv2(Vector2 a, Vector2 b, float p) {
    return (Vector2){ lerpf(a.x, b.x, p), lerpf(a.y, b.y, p) };
}

Vector2 two_form_solve_elbow_vec_circles(Vector2 shoulder, Vector2 end_effector, float l1, float l2, int elbow_direction_sign) {
    Vector2 u = { end_effector.x - shoulder.x, end_effector.y - shoulder.y };
    float n = u.x * u.x + u.y * u.y;
    float inv_n = 1.0f / n;

    float a = (n + l1 * l1 - l2 * l2) * 0.5f * inv_n;
    float h = sqrtf(fmaxf(l1 * l1 * inv_n - a * a, 0.0f));

    Vector2 au = { a * u.x, a * u.y };
    Vector2 hp = { h *-u.y * elbow_direction_sign, h * u.x * elbow_direction_sign };

    return (Vector2){ au.x + hp.x, au.y + hp.y };
}

// credit to Inigo Quilez, "Simple IK": https://iquilezles.org/articles/simpleik/
Vector2 two_form_solve_elbow_vec_quilez(Vector2 shoulder, Vector2 end_effector, float l1, float l2, int elbow_direction_sign) {
    Vector2 p = { end_effector.x - shoulder.x, end_effector.y - shoulder.y };
    float h = p.x * p.x + p.y * p.y;
    float w = h + l1 * l1 - l2 * l2;
    float s = fmaxf(4.0f * l1 * l1 * h - w * w, 0.0f);
    float k = sqrtf(s) * elbow_direction_sign;
    float inv = 0.5f / h;

    return (Vector2){ (w * p.x - p.y * k) * inv, (w * p.y + p.x * k) * inv };
}

Vector2 two_form_solve_elbow_vec_acosf(Vector2 shoulder, Vector2 end_effector, float l1, float l2, int elbow_direction_sign) {
    float x = end_effector.x - shoulder.x;
    float y = end_effector.y - shoulder.y;

    float numerator = l1 * l1 + x * x + y * y - l2 * l2;
    float denominator = 2.0f * l1 * sqrtf(x * x + y * y);

    float elbow_angle = acosf(numerator / denominator);
    if (elbow_angle != elbow_angle) {
        elbow_angle = 0.0f;
    }

    float end_effector_angle = atan2f(y, x);
    float final_angle = end_effector_angle + elbow_angle * elbow_direction_sign;

    return (Vector2){ cosf(final_angle) * l1, sinf(final_angle) * l1 };
}

typedef Vector2 (*elbow_solver)(Vector2 shoulder, Vector2 end_effector, float l1, float l2, int elbow_direction_sign);

int main(void) {
    InitWindow(SCREEN_WIDTH, SCREEN_HEIGHT, "Bird Demo");
    SetTargetFPS(60);

    float velocity = 0.0f;
    float radius = 30.0f;
    float target_radius = 15.0f;
    float player_speed = 400.0f;
    float player_acceleration = 10.0f;
    float player_height = 140.0f;
    float floor_height = 60.0f;
    float leg_thickness = 8.0f;
    float leg_length = 160.0f;
    float upper_leg_proportion = 0.5f;

    float stride_length = 150.0f;
    float step_stance_start[2] = { 0.0f, 0.5f };
    float step_stance_end[2] = { 0.55f, 0.05f };
    float gait_phase = 0.0f;

    Vector2 player_pos = { SCREEN_WIDTH * 0.5f, SCREEN_HEIGHT - player_height - floor_height };
    Vector2 feet[2] = { { player_pos.x + 40, player_pos.y + player_height }, { player_pos.x, player_pos.y + player_height } };
    Vector2 step_target = { player_pos.x + velocity / player_speed * stride_length / 2.0f, player_pos.y + player_height };

    elbow_solver elbow_solvers[] = { two_form_solve_elbow_vec_circles, two_form_solve_elbow_vec_acosf, two_form_solve_elbow_vec_quilez };
    const char *elbow_solver_names[] = { "circles", "acosf", "iq" };
    int elbow_solver_count = sizeof(elbow_solvers) / sizeof(elbow_solvers[0]);
    int elbow_solver_index = 0;

    double elbow_time_window = 0.5;
    double elbow_time_sum = 0.0;
    int elbow_time_frames = 0;
    double elbow_time_window_start = GetTime();
    double elbow_time_avg = 0.0;

    int feet_step_triggered[2] = { 0 };
    Vector2 feet_step_start[2] = { 0 };

    int mouse_limb = 0;     // limb 0 follows the mouse instead of the gait
    int knee_joint = 0;     // 0: ankle (joint bends backward, bird-like), 1: knee (joint bends forward)
    while (!WindowShouldClose()) {
        if (IsKeyPressed(KEY_M)) mouse_limb = !mouse_limb;
        if (IsKeyPressed(KEY_K)) knee_joint = !knee_joint;
        upper_leg_proportion += (IsKeyDown(KEY_UP) - IsKeyDown(KEY_DOWN)) * 0.5f * UPDATE_DT;
        upper_leg_proportion = fminf(fmaxf(upper_leg_proportion, 0.05f), 0.95f);
        if (IsKeyPressed(KEY_TAB)) {
            elbow_solver_index = (elbow_solver_index + 1) % elbow_solver_count;
            elbow_time_sum = 0.0;
            elbow_time_frames = 0;
            elbow_time_window_start = GetTime();
        }
        elbow_solver solve_elbow_vec = elbow_solvers[elbow_solver_index];
        double elbow_time = 0.0;

        int left_right = (IsKeyDown(KEY_D) || IsKeyDown(KEY_RIGHT)) - (IsKeyDown(KEY_A) || IsKeyDown(KEY_LEFT));

        velocity += left_right * player_acceleration;;
        if (fabsf(velocity) > player_speed) {
            velocity = fsign(velocity) * player_speed;
        }

        player_pos.x += velocity * UPDATE_DT;

        step_target.x = player_pos.x + velocity / player_speed * stride_length / 2.0f;

        BeginDrawing();
        ClearBackground(BLACK);

        float phase_step = (fabsf(velocity) * UPDATE_DT) / stride_length;
        gait_phase = fmodf(gait_phase + phase_step, 1.0f);
        if (gait_phase < 0.0f) {
            gait_phase += 1.0f;
        }

        for (int i = 0; i < 2; i++) {
            float phase = fmodf(gait_phase, 1.0f);
            if (phase < 0.0f) phase += 1.0f;

            int foot_in_swing;
            if (step_stance_start[i] <= step_stance_end[i]) {
                foot_in_swing = !(phase >= step_stance_start[i] && phase < step_stance_end[i]);
            } else {
                foot_in_swing = !((phase >= step_stance_start[i]) || (phase < step_stance_end[i]));
            }

            if (feet_step_triggered[i] == 0 && foot_in_swing) {
                feet_step_triggered[i] = 1;
                feet_step_start[i] = feet[i];
                feet_step_start[i].y = player_pos.y + player_height;
            } else if (feet_step_triggered[i] == 1 && !foot_in_swing) {
                feet_step_triggered[i] = 0;
            }

            if (feet_step_triggered[i]) {
                float swing_start = step_stance_end[i];
                float swing_end   = step_stance_start[i];

                float swing_len = swing_end - swing_start;
                if (swing_len < 0.0f) swing_len += 1.0f;

                float swing_t = phase - swing_start;
                if (swing_t < 0.0f) swing_t += 1.0f;

                float step_progress = swing_t / swing_len;
                if (step_progress < 0.0f) step_progress = 0.0f;
                if (step_progress > 1.0f) step_progress = 1.0f;

                Vector2 foot_target = lerpv2(feet_step_start[i], step_target, step_progress);

                feet[i] = foot_target;
            }

            typedef enum reachability {
                REACHABLE,
                FAR,
                CLOSE,
            } reachability;

            Vector2 limb_target = (mouse_limb && i == 0) ? GetMousePosition() : feet[i];
            Vector2 u = { limb_target.x - player_pos.x, limb_target.y - player_pos.y };
            float n = u.x * u.x + u.y * u.y;

            float l1 = leg_length * upper_leg_proportion;
            float l2 = leg_length * (1.0f - upper_leg_proportion);

            reachability limb_reachability = REACHABLE;
            if (n >= (l1 + l2) * (l1 + l2))
                limb_reachability = FAR;
            else if (n < (l1 - l2) * (l1 - l2))
                limb_reachability = CLOSE;

            float   inv_d;
            Vector2 elbow_vec;
            Vector2 foot_pos_constrained;
            int elbow_direction_sign = (int)fsign(velocity) * (knee_joint ? -1 : 1);
            double elbow_start = GetTime();
            switch (limb_reachability)
            {
                case REACHABLE:
                    foot_pos_constrained = limb_target;
                    elbow_vec = solve_elbow_vec(player_pos, foot_pos_constrained, l1, l2, elbow_direction_sign);
                    break;
                case FAR:
                    inv_d = 1.0f / sqrtf(n);
                    elbow_vec = (Vector2){ l1 * u.x * inv_d, l1 * u.y * inv_d};
                    foot_pos_constrained = (Vector2){ player_pos.x + (l1 + l2) * u.x * inv_d, player_pos.y + (l1 + l2) * u.y * inv_d };
                    break;
                case CLOSE:
                    inv_d = 1.0f / sqrtf(n);
                    l1 *= elbow_direction_sign;
                    elbow_vec = (Vector2){ l1 * u.x * inv_d, l1 * u.y * inv_d };
                    foot_pos_constrained = (Vector2){ player_pos.x + (l1 - l2) * u.x * inv_d, player_pos.y + (l1 - l2) * u.y * inv_d };
                    break;
            }
            elbow_time += GetTime() - elbow_start;

            DrawCircleV(player_pos, radius, WHITE);

            Vector2 elbow_pos = { player_pos.x + elbow_vec.x, player_pos.y + elbow_vec.y };

            Color foot_color = feet_step_triggered[i] ? YELLOW : WHITE;
            DrawLineEx(player_pos, elbow_pos, leg_thickness, WHITE);
            DrawLineEx(elbow_pos, foot_pos_constrained, leg_thickness, WHITE);
            DrawCircleLinesV(limb_target, target_radius, foot_color);
        }

        DrawCircleV(step_target, target_radius, YELLOW);

        elbow_time_sum += elbow_time;
        elbow_time_frames++;
        if (GetTime() - elbow_time_window_start >= elbow_time_window) {
            elbow_time_avg = elbow_time_sum / elbow_time_frames;
            elbow_time_sum = 0.0;
            elbow_time_frames = 0;
            elbow_time_window_start = GetTime();
        }

        DrawFPS(10, 10);
        DrawText(TextFormat("solver: %s (TAB to toggle)", elbow_solver_names[elbow_solver_index]), 10, 35, 20, WHITE);
        DrawText(TextFormat("elbow time: %.0f ns", elbow_time_avg * 1e9), 10, 60, 20, WHITE);
        DrawText(TextFormat("limb 0: %s (M to toggle)", mouse_limb ? "mouse" : "walk"), 10, 85, 20, WHITE);
        DrawText(TextFormat("joint: %s (K to toggle)", knee_joint ? "knee" : "ankle"), 10, 110, 20, WHITE);
        DrawText(TextFormat("upper leg: %.2f (UP/DOWN)", upper_leg_proportion), 10, 135, 20, WHITE);

        EndDrawing();
    }

    CloseWindow();
    return 0;
}
