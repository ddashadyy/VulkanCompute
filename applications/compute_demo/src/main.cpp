#include <vkc/vkc.hpp>
#include <iostream>
#include <string_view>
#include <vector>

int main(int argc, char** argv)
try
{
    const bool validate = argc == 2 && std::string_view(argv[1]) == "--validate";
    vkc::Context gpu(validate);
    std::cout << "GPU: " << gpu.caps().name << '\n';

    constexpr std::uint32_t count = 1'000'003; // Exercises a partial workgroup.
    constexpr auto bytes = count * sizeof(float);
    constexpr float factor = 2.5f;

    std::vector<float> a(count), b(count), sums(count), results(count);
    for (std::uint32_t i = 0; i < count; ++i)
    {
        a[i] = float(i % 101) - 2.0f;
        b[i] = float(i % 17) + 1.0f;
    }

    vkc::Buffer x(gpu, bytes), y(gpu, bytes), sum(gpu, bytes), result(gpu, bytes);

    const std::filesystem::path shaders = VKC_SHADER_DIR;

    vkc::Kernel add(gpu, shaders / "add.spv", {.localSize = 128, .bindings = 3});
    vkc::Kernel scale(gpu, shaders / "scale.spv", {.localSize = 128, .bindings = 2, .pushBytes = sizeof(factor)});

    auto addition = add.bind(x, y, sum);
    auto scaling = scale.bind(sum, result);

    vkc::CommandList cmd(gpu);
    cmd.begin();
    cmd.upload(x, a);
    cmd.upload(y, b);
    cmd.dispatch(addition, count); // sum = x + y
    cmd.barrier();
    cmd.dispatch(scaling, count, factor); // result = sum * factor
    auto sumHost = cmd.download(sum);
    auto resultHost = cmd.download(result);
    cmd.end();
    cmd.submit().wait();

    sumHost.read(sums);
    resultHost.read(results);
    for (std::uint32_t i = 0; i < count; ++i)
    {
        const float expected = a[i] + b[i];
        if (sums[i] != expected || results[i] != expected * factor)
        {
            std::cerr << "Mismatch at " << i << ": sum=" << sums[i] << ", result=" << results[i] << '\n';
            return 1;
        }
        if (i < 5 || i == count - 1)
            std::cout << '[' << i << "] " << a[i] << " + " << b[i] << " = " << sums[i] << ", multiplied by " << factor
                      << " = " << results[i] << '\n';
    }
    if (gpu.validationErrors())
        return 1;
    std::cout << "PASS: both GPU results match the CPU for " << count << " elements.\n";
}
catch (const std::exception& error)
{
    std::cerr << error.what() << '\n';
    return 1;
}
