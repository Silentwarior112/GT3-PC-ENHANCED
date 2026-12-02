/* T456_car_model_file.h - the loaded car model file (translation unit T456,
 * unit u102).
 *
 * The plan put CarModelFile in T061_car_get_control.h (u021 defined it most
 * fully); this unit relocates it.
 */
#ifndef GAME_T456_CAR_MODEL_FILE_H
#define GAME_T456_CAR_MODEL_FILE_H

#include <cstdint>

struct CarModelInfo;                            /* T455 (pointers only) */
class ModelSet;                                 /* T451 */
struct TireFile2;                               /* T447 */
struct WheelFile2;                              /* T447 */

/* Disk layout shared by the menu and race loaders. A copy of a loaded car
 * keeps the same outer offsets. Each child has its own relocation base. */
struct CarModelFile {
    uint32_t savedBase, infoAddress, bodyAddress, tireAddress, wheelAddress, auxAddress;

    CarModelInfo *info() { return part<CarModelInfo>(infoAddress); }
    const CarModelInfo *info() const { return part<const CarModelInfo>(infoAddress); }
    ModelSet *body() { return part<ModelSet>(bodyAddress); }
    TireFile2 *tire() { return part<TireFile2>(tireAddress); }
    WheelFile2 *wheel() { return part<WheelFile2>(wheelAddress); }

private:
    // Trusted game allocation. Readers with a known byte extent use CarFileView.
    template<class T> T *part(uint32_t address) const
    {
        return address ? reinterpret_cast<T *>(reinterpret_cast<uintptr_t>(this) +
                                                (address - savedBase)) : nullptr;
    }
};
static_assert(sizeof(CarModelFile) == 0x18);
/* Relocates the children, including after the game copies a loaded car. */
void  carmodelfile_relocate(struct CarModelFile *f);            /* 0x002272B0 */
/* The free space after the file: the end of the wheel file (its size at
 * +0x0C), 64-byte aligned. */
void *carmodelfile_work_area(struct CarModelFile *f);           /* 0x00227358 */

#endif /* GAME_T456_CAR_MODEL_FILE_H */
