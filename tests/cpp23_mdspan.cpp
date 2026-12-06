// C++23 std::mdspan: a multidimensional view of contiguous data.
// Each check prints OK or NG; the exit status is 1 if any is NG.
#include <version>
#ifndef __cpp_lib_mdspan
#error "std::mdspan is not supported"
#endif
#ifndef __cpp_lib_format_ranges
#error "formatting of ranges is not supported"
#endif
#ifndef __cpp_lib_print
#error "std::print is not supported"
#endif

#include <mdspan>
#include <print>
#include <string_view>
#include <vector>

static int failures = 0;

static void check(std::string_view name, bool ok)
{
    std::println("{}: {}", ok ? "OK" : "NG", name);
    if (!ok) {
        failures++;
    }
}

int main()
{
    std::vector<int> data(12);
    for (int i = 0; i < 12; i++) {
        data[i] = i;
    }

    // 3 rows x 4 columns over the same data
    std::mdspan grid(data.data(), 3, 4);
    check("mdspan: extents", grid.rank() == 2 && grid.extent(0) == 3 && grid.extent(1) == 4);
    check("mdspan: element", grid[1, 2] == 6);

    // Writes through the view
    grid[2, 3] = 100;
    check("mdspan: write", data[11] == 100);

    // Sum of each row
    std::vector<int> rowSums;
    for (std::size_t r = 0; r < grid.extent(0); r++) {
        int sum = 0;
        for (std::size_t c = 0; c < grid.extent(1); c++) {
            sum += grid[r, c];
        }
        rowSums.push_back(sum);
    }
    std::println("row sums = {}", rowSums);
    check("mdspan: row sums", rowSums == std::vector {6, 22, 127});

    return failures ? 1 : 0;
}
