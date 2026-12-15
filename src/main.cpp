#include "../include/Reader.h"
#include "../include/Analyzer.h"
#include "Exception.h"
#include <iostream>
#include <string>
#include <numeric>

using namespace Datum_Utility;

bool skip_trivia(Reader::CharStream& input) {
    while(input.peek() != -1) {
        int c = input.peek();
        if(std::isspace(static_cast<unsigned char>(c))) {
            input.get();
        } else if(c == ';') {
            while(input.peek() != -1 && input.get() != '\n') {} 
        } else {
            return true;
        }
    }
    return false;
}
int main() {
    Frame::CompileEnv compile_env;
    auto global_env = Evaluator::make_global_environment(compile_env);

    Reader::CharStream input(std::cin);
    while(true) {
        std::cout << "> " << std::flush;
        if(!skip_trivia(input)) {
            std::cout << "\n";
            break;
        }

        Datum datum(NilAccessor::nil_datum());
        try{
            datum = Reader::read_datum(input);
        } catch(const std::exception& e) {
            std::cout << "Reader error: " <<e.what() << "\n";
            int c;
            while((c = input.get()) != -1 && c != '\n') {}
            continue;
        }
        try{
            auto ast = Analyzer::analyze(datum, compile_env);
            auto value = Evaluator::evaluate(*ast.get(), *global_env, true);

            if(value.getType() != Datum_Type::D_Void) {
                value.base->write(std::cout);
                std::cout << "\n";
            }
        } catch(const std::exception& e) {
            std::cerr << "ERROR\n"; 
            // std::cout << "Error: " << e.what() << "\n";
        }
    }
    return 0;
}