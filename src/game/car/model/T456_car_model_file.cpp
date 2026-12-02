/* T456_car_model_file.cpp - CarModelFile, a loaded car model file: the
 * description (T455), the body (a ModelSet, T451), the tyre and wheel
 * files (T447) (unit u102). */
#include "engine/gfx/model_set_internal.h"
#include "game/car/model/T456_car_model_file.h"

// FUNC 0x002272B0 carmodelfile_relocate
void carmodelfile_relocate(CarModelFile *f)
{
    if (auto *info = f->info())
        carmodelinfo_relocate(info);
    if (auto *body = f->body())
        modelset_relocate(body);
    if (auto *tire = f->tire())
        tire_file_relocate(tire);
    if (auto *wheel = f->wheel())
        wheel_file_relocate(wheel);
}

/* The end of the wheel file (the last part of the file), 64-byte aligned:
 * the free space after the file. */
// FUNC 0x00227358 carmodelfile_work_area
void *carmodelfile_work_area(CarModelFile *f)
{
    auto *wheel = f->wheel();
    uintptr_t end = reinterpret_cast<uintptr_t>(wheel) + wheel->size;
    return reinterpret_cast<void *>((end + 63) & ~uintptr_t(63));
}
