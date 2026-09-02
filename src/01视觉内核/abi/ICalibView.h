#pragma once
#include <HalconCpp.h>
namespace quartz::abi {
// 20260902 ZJH 算子访问标定的只读接口（对位扩展的落点，spec §15）。S5 才有实现；没有标定时 hasScale 为 false
class ICalibView {
public:
    virtual ~ICalibView() = default;
    virtual bool hasScale() const = 0;
    virtual double mmPerPixel() const = 0;
    virtual HalconCpp::HHomMat2D worldFromPixel() const = 0;
    // 新虚函数只准追加在末尾
};
}
