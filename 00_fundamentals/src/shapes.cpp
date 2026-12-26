#include "shapes.hpp"

#include <numbers>

// Definition of static class member (lives in .bss, zero-initialized once)
int Shape::active_count_ = 0;

Shape::Shape() { ++active_count_; }
Shape::~Shape() { --active_count_; }

int Shape::active_count() { return active_count_; }

Circle::Circle(double radius) : radius_(radius) {}

double Circle::area() const {
    return std::numbers::pi * radius_ * radius_;
}

std::string Circle::name() const { return "Circle"; }

Rectangle::Rectangle(double width, double height) : width_(width), height_(height) {}

double Rectangle::area() const {
    return width_ * height_;
}

std::string Rectangle::name() const { return "Rectangle"; }

extern "C" double shapes_compute_circle_area(double radius) {
    return std::numbers::pi * radius * radius;
}
