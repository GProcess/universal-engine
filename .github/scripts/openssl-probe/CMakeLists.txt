cmake_minimum_required(VERSION 3.25)
project(UniversalEngineOpenSSLProbe LANGUAGES CXX)

find_package(OpenSSL 3.5.10 EXACT REQUIRED COMPONENTS SSL Crypto)
add_executable(ue-openssl-probe main.cpp)
target_compile_features(ue-openssl-probe PRIVATE cxx_std_23)
target_compile_options(ue-openssl-probe PRIVATE /W4 /WX /permissive-)
target_link_libraries(ue-openssl-probe PRIVATE OpenSSL::SSL OpenSSL::Crypto)
