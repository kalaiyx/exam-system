#pragma once

#include "AppError.h"

#include <memory>
#include <string>

// Concept: encapsulation. The data is private. Other code uses the public functions.
class User {
private:
    int id;
    std::string name;
    std::string registerNo;
    std::string role;

public:
    User(int id, std::string name, std::string registerNo, std::string role)
        : id(id), name(std::move(name)), registerNo(std::move(registerNo)), role(std::move(role)) {}

    // Concept: destructor. Virtual so a Student can be deleted through a User pointer.
    virtual ~User() {}

    int getId() const { return id; }
    std::string getName() const { return name; }
    std::string getRegisterNo() const { return registerNo; }
    std::string getRole() const { return role; }

    // Concept: polymorphism. Student and Admin each return their own home page.
    virtual std::string homePage() const = 0;
};

// Concept: inheritance. Student is a User.
class Student : public User {
public:
    Student(int id, std::string name, std::string registerNo)
        : User(id, std::move(name), std::move(registerNo), "student") {}

    std::string homePage() const override { return "/dashboard.html"; }
};

// Concept: inheritance. Admin is a User.
class Admin : public User {
public:
    Admin(int id, std::string name, std::string registerNo)
        : User(id, std::move(name), std::move(registerNo), "admin") {}

    std::string homePage() const override { return "/admin.html"; }
};

// Builds the right child object and returns it as a base User pointer.
inline std::unique_ptr<User> makeUser(int id,
                                       const std::string& name,
                                       const std::string& registerNo,
                                       const std::string& role) {
    if (role == "admin") {
        return std::make_unique<Admin>(id, name, registerNo);
    }
    if (role == "student") {
        return std::make_unique<Student>(id, name, registerNo);
    }
    throw AppError(500, "Something went wrong. Please try again.");
}
