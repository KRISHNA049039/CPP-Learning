#pragma once

#include <string>

// Abstract base class (Interface) demonstrating OOP, virtual dispatch,
// virtual destructor, and a static class member shared across all instances.
class Shape {
public:
    Shape();
    virtual ~Shape();

    // Pure virtual functions (= 0) make Shape abstract
    virtual double area() const = 0;
    virtual std::string name() const = 0;

    // Static member function accesses static class data
    static int active_count();

private:
    static int active_count_; // Declaration only; defined once in shapes.cpp
};

class Circle : public Shape {
public:
    explicit Circle(double radius);
    double area() const override;
    std::string name() const override;
    double radius() const { return radius_; }

private:
    double radius_;
};

class Rectangle : public Shape {
public:
    Rectangle(double width, double height);
    double area() const override;
    std::string name() const override;

private:
    double width_;
    double height_;
};

// extern "C" disables C++ name mangling so C/Python/Rust can call this symbol directly.
extern "C" double shapes_compute_circle_area(double radius);
