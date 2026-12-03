#include "game/car/physics/T376_car_box_walls.h"
#include "game/course/T179_course_data.h"
#include "game/course/T457_runway.h"
#include "game/race/core/T153_race_course.h"
#include "platform/fpu.h"
#include <cstdio>

static bool check_grid_heading()
{
    // The B-1 grid record and its starting heading from the PAL disc.
    static RunwayGrid grid{};
    static Runway runway{};
    CourseData data{};
    RaceCourse course;
    grid.angle = -1.2246063538223773e-16f;
    runway.grid = ee_static_address(&grid);
    data.runway = ee_static_address(&runway);
    course.data = &data;
    const float heading = course.getGridAngle(0);
    course.data = nullptr; // The fixture owns the course data.
    if (heading == 0x1.921fb6p+1f)
        return true;
    fprintf(stderr, "grid heading %a, expected %a\n", heading, 0x1.921fb6p+1f);
    return false;
}

// Exercise both paths that integrate the pose, in the FPU mode used by the game.
static bool check_step(float position, float move, float expected, float halfway)
{
    static CarBox box;
    box.t = 0.0f;
    box.tEnd = box.dt = 1.0f;
    box.pos = {position, -position};
    box.vel = {move, -move};
    box.posZ = position;
    box.velZ = move;
    box.yaw = -position;
    box.yawRate = -move;
    car_box_predict(&box);
    car_box_advance(&box, 0.5f);
    if (box.next.x == expected && box.next.y == -expected &&
        box.nextZ == expected && box.nextYaw == -expected &&
        box.pos.x == halfway && box.pos.y == -halfway &&
        box.posZ == halfway && box.yaw == -halfway)
        return true;
    fprintf(stderr, "position %a, move %a: predicted (%a, %a, %a, %a), halfway (%a, %a, %a, %a)\n",
            position, move, box.next.x, box.next.y, box.nextZ, box.nextYaw,
            box.pos.x, box.pos.y, box.posZ, box.yaw);
    return false;
}

int main()
{
    fpu::set_game_mode();
    const float start = 1619.5751953125f; // B-1 Beetle, pedals released
    const float ulp = 0x1p-13f;
    return check_grid_heading() &&
           check_step(start, -0x1p-17f, start, start) &&
           check_step(start, -ulp * 0.75f, start - ulp, start) &&
           check_step(start, -ulp * 1.25f, start - ulp, start - ulp) &&
           check_step(0x1p-20f, -4.0f, -4.0f + 0x1p-20f, -2.0f + 0x1p-20f) &&
           check_step(0x1p-30f, -4.0f, -4.0f, -2.0f) &&
           check_step(0.25f, -0.5f, -0.25f, 0.0f) ? 0 : 1;
}
