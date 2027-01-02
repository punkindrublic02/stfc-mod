#include "features/preset_refresh.h"

#include <array>
#include <iostream>
#include <stdexcept>

int main()
{
  try {
    constexpr int64_t            slot = 1931516794494080385;
    const std::array<int64_t, 4> imported{9007199254740993, 22, 33, 44};
    auto                         ship = imported;
    ship[1]                           = 55;
    const auto matches = [&](int64_t row_slot, int32_t row_order, std::string_view name, auto& officers) {
      return preset_refresh::Matches(slot, 0, "Website crew", imported, row_slot, row_order, name, officers);
    };
    if (!matches(slot, 0, "Website crew", imported) || matches(slot, 0, "Website crew", ship)
        || matches(slot + 1, 0, "Website crew", imported) || matches(slot, 1, "Website crew", imported)
        || matches(slot, 0, "Old crew", imported))
      throw std::runtime_error("Preset refresh must follow the saved slot, not the current ship or another preset");
    const std::array<int64_t, 3> short_row{9007199254740993, 22, 33};
    if (preset_refresh::Matches(slot, 0, "Website crew", imported, slot, 0, "Website crew", short_row))
      throw std::runtime_error("Incomplete readback cannot be displayed as the imported crew");
    const std::array<int64_t, 4> empty{-1, 22, 33, 0}, native_empty{0, 22, 33, -1};
    if (!preset_refresh::Matches(slot, 0, "empty seats", empty, slot, 0, "empty seats", native_empty))
      throw std::runtime_error("Native empty seats normalize without moving officers");
    std::cout << "Preset display: exact saved slot, ordered officers and 64-bit identity passed\n";
  } catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
  }
}
