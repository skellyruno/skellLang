// Owned independent DSP fixture. No input binary loading or user secrets.
#include <array>
#include <iostream>
#include <iomanip>
#include <string_view>
int main(int argc, char** argv) {
    if (argc != 2) return 2;
    const std::string_view mode(argv[1]);
    if (mode != "impulse" && mode != "heldout") return 2;
    constexpr std::array<double,4> taps{0.25,-0.125,0.0625,0.03125};
    std::array<double,4> state{};
    std::cout << std::setprecision(17);
    for (int i=0; i<128; ++i) {
        const double x=mode=="impulse" ? (i==0?1.0:0.0) : ((i*17)%31-15)/32.0;
        for (int j=3;j>0;--j) state[j]=state[j-1];
        state[0]=x;
        double y=0;
        for (int j=0;j<4;++j) y+=taps[j]*state[j];
        std::cout << x << ',' << y << '\n';
    }
}
