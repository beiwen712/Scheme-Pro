#include "Reader.h"
#include "Exception.h"

#include <stdexcept>
#include <numeric>

namespace Lexer {
    bool validSymbol(const std::string& symbol)
    {
        // TODO Reader: Which ordinary and peculiar identifiers are valid?
        if(symbol.empty()) return false;
        if(symbol == "+" || symbol == "-" || symbol == "...") return true;

        if(!CharSets::is_initial(symbol[0])) return false;
        for(size_t i = 1; i < symbol.size(); ++i) {
            if(!CharSets::is_special_subsequent(symbol[i])) {
                return false;
            }
        }
        return true;
    }

    bool CharSets::is_digit(char ch)
    {
        // TODO Reader: Which characters are ASCII decimal digits?
        return ch >= '0' && ch <= '9';
    }

    bool CharSets::is_hex_digit(char ch)
    {
        // TODO Reader: Which characters are hexadecimal digits?
        return is_digit(ch) || (ch >= 'a' && ch <= 'f') || (ch >= 'A' && ch <= 'F');
    }

    bool CharSets::is_initial(char ch)
    {
        // TODO Reader: Which characters may begin an identifier?
        return (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') ||
                ch == '!' || ch == '$' || ch == '%' || ch == '&' || ch == '*' ||
                ch == '/' || ch == ':' || ch == '<' || ch == '=' || ch == '>' ||
                ch == '?' || ch == '^' || ch == '_' || ch == '~';    
    }

    bool CharSets::is_special_subsequent(char ch)
    {
        // TODO Reader: Which punctuation may follow an identifier's first character?
        return is_initial(ch) || is_digit(ch) || 
                ch == '+' || ch == '-' || ch == '.' || ch == '@';
    }

    bool CharSets::is_peculiar_identifier(char ch)
    {
        // TODO Reader: Which single special characters are identifiers?
        return ch == '+' || ch == '-';
    }

    bool CharSets::is_delimiter(char ch)
    {
        // TODO Reader: Which whitespace and punctuation characters delimit tokens?
        return std::isspace(static_cast<unsigned char>(ch)) ||
                ch == '(' || ch == ')' ||
                ch == '[' || ch == ']' ||
                ch == '"' || ch == ';' || ch == '\'';
    }

    bool digit_check(size_t radix, char ch)
    {   
        // TODO Reader: How should a digit be checked against the selected radix?
        int val = -1;
        if(ch >= '0' && ch <= '9') val = ch - '0';
        else if(ch >= 'a' && ch <= 'f') val = ch - 'a' + 10;
        else if(ch >= 'A' && ch <= 'F') val = ch - 'A' + 10;
        return val >= 0 && static_cast<size_t>(val) < radix;
    }

    std::optional<std::variant<int, std::pair<int, int>>>
    validNumber(const std::string& number)
    {
        // TODO Reader: How should integers and exact rational numbers be distinguished?
        if(number.empty()) return std::nullopt;
        size_t radix = 10;
        size_t pos = 0;

        //1. 解析前缀
        if(number.size() >= 2 && number[0] == '#') {
            // char profix = std::tolower(static_cast<unsigned char>(number[1]));
            char profix = number[1];
            if(profix == 'b') radix = 2;
            else if(profix == 'o') radix = 8;
            else if(profix == 'd') radix = 10;
            else if(profix == 'x') radix = 16;
            else return std::nullopt;
            pos = 2;
        }
        //2. 正负号
        bool is_negative = false;
        if(pos < number.size() && (number[pos] == '+' || number[pos] == '-')) {
            is_negative = (number[pos] == '-');
            pos++;
        }
        if(pos >= number.size()) return std::nullopt;
        //3. 辅助函数
        auto parse_int = [&](const std::string& str) -> std::optional<long long> {
            if(str.empty()) return std::nullopt;
            long long val = 0;
            for(char ch : str) {
                if(!digit_check(radix, ch)) return std::nullopt;
                int digit = 0;
                if(ch >= '0' && ch <= '9') digit = ch - '0';
                else if(ch >= 'a' && ch <= 'f') digit = ch - 'a' + 10;
                else if(ch >= 'A' && ch <= 'F') digit = ch - 'A' + 10;
                if(val > (2147483648LL - digit) / radix) return std::nullopt;
                val = val * radix + digit; 
            } 
            return val;
        };
        //4. 查找是否有分数线 '/' 区分分子分母
        size_t slash_pos = number.find('/', pos);
        if(slash_pos != std::string::npos) {
            std::string num_str = number.substr(pos, slash_pos - pos);
            std::string den_str = number.substr(slash_pos + 1);
            auto numerator = parse_int(num_str);
            auto denominator = parse_int(den_str);
            if(!numerator || !denominator || *denominator == 0) return std::nullopt;
            if(*denominator > 2147483647LL) return std::nullopt;
            long long num_val = is_negative ? -*numerator : *numerator;
            long long g = std::gcd(std::abs(num_val), *denominator);
            long long num = num_val / g, den = *denominator / g;
            if(num < -2147483648LL || num > 2147483647LL || den > 2147483747LL) return std::nullopt;
            if(den == 1) return static_cast<int>(num);
            return std::make_pair(static_cast<int>(num), static_cast<int>(den));
        } else {
            std::string num_str = number.substr(pos);
            auto numerator = parse_int(num_str);
            if(!numerator) return std::nullopt;
            long long num_val = is_negative ? -*numerator : *numerator;
            if(num_val >= -2147483648LL && num_val <= 2147483647LL)
                return static_cast<int>(num_val);
            else   
                return std::nullopt;
        }
    }
}

namespace Reader {
    CharStream::CharStream(std::istream& input) : in_(input) {}

    int CharStream::peek() const
    {
        return in_.peek();
    }

    int CharStream::get()
    {
        const int character = in_.get();
        if (character == '\n') ++line_;
        return character;
    }
    //1. 跳过空白和行注释
    void skip_whitespace_and_comments(CharStream& stream) {
        while(true) {
            int c = stream.peek();
            if(c == -1) return;

            if(std::isspace(static_cast<unsigned char>(c))) {
                stream.get();
            }
            
            else if(c == ';') {
                while(c != -1 && c != '\n') {
                    c = stream.get();
                }
            } else {
                break;
            }
        }
    }
    //2. 读取完整的 token
    std::string read_token(CharStream& stream) {
        std::string token;
        while(true) {
            int c = stream.peek();
            if(c == -1 || Lexer::CharSets::is_delimiter(static_cast<char>(c))) {
                break;
            }
            token.push_back(static_cast<char>(stream.get()));
        }
        return token;
    }
    //3. 解析 ...
    Datum read_string(CharStream& stream) {
        std::string result;
        while(true) {
            int c = stream.get();
            if(c == -1) throw std::runtime_error("Unclosed string.");
            if(c == '"') break;
            
            if(c == '\\') {
                int esc = stream.get();
                if(esc == -1) throw std::runtime_error("EOF after escape character");
                switch(esc) {
                    case 'n': result += '\n'; break;
                    case 't': result += '\t'; break;
                    case '\\': result += '\\'; break;
                    case '"': result += '"'; break;
                    default: throw std::runtime_error("Invalid escape sequence");
                }
            } else {
                result += static_cast<char>(c);
            }
        } 
        return Datum(std::make_shared<StringDatum>(result));
    }
    //4. 解析 #t #f #\a
    Datum read_hash(CharStream& stream) {
        int c = stream.peek();
        if(c == 't' || c == 'f') {
            stream.get();
            int next = stream.peek();
            if(next != -1 && !Lexer::CharSets::is_delimiter(static_cast<char>(next))) {
                throw std::runtime_error("Invalid boolean literal");
            }
            return Datum(std::make_shared<BooleanDatum>(c == 't'));
        } else if(c == '\\') {
            stream.get();
            int ch = stream.get();
            if(ch == -1) throw std::runtime_error("EOF after #\\");
            return Datum(std::make_shared<CharacterDatum>(static_cast<char>(ch)));
        } else {
            throw std::runtime_error("Unknown hash syntax");
        }
    }
    //5. 解析列表和点对 (...)
    Datum read_list(CharStream& stream, char close_char) {
        std::vector<Datum> elements;
        bool has_dot = false;
        Datum dot_tail = Datum(NilAccessor::nil_datum());
        //初始化一个空的
        while(true) {
            skip_whitespace_and_comments(stream);
            int c = stream.peek();
            if(c == -1) throw std::runtime_error("Unexpected EOF in list");
            if(c == close_char) {
                stream.get();
                break;
            }
            if(c == '.') {
                stream.get();

                int after_dot = stream.peek();
                if(after_dot != -1 && !Lexer::CharSets::is_delimiter(static_cast<char>(after_dot))) {
                    std::string token = ".";
                    while(true) {
                        int cc = stream.peek();
                        if(cc == -1 || Lexer::CharSets::is_delimiter(static_cast<char>(cc))) break;
                        token.push_back(static_cast<char>(stream.get()));
                    }
                    if(Lexer::validSymbol(token)) {
                        elements.push_back(Datum(std::make_shared<SymbolDatum>(token)));
                        continue;
                    }
                    throw std::runtime_error("Invalid symbol: " + token);
                }
                skip_whitespace_and_comments(stream);
                int next_c = stream.peek();
                if(next_c == close_char) {
                    throw std::runtime_error("Dot followed by nothing");
                }
                
                if(elements.empty()) throw std::runtime_error("Dot before any element");
                if(has_dot) throw std::runtime_error("Multiple dots in list");
                has_dot = true;
                dot_tail = read_datum(stream);

                skip_whitespace_and_comments(stream);
                if(stream.peek() != close_char) {
                    throw std::runtime_error("Expected closing paren after dot tail");
                }
                stream.get();
                break;
            }
            if(has_dot) {
                throw std::runtime_error("Elements after dot in list");
            }
            elements.push_back(read_datum(stream));
        }
        Datum result = has_dot ? dot_tail : Datum(NilAccessor::nil_datum());
        for(auto it = elements.rbegin(); it != elements.rend(); ++it) {
            result = Datum(std::make_shared<PairDatum>(std::make_pair(*it, result)));
        }
        return result;
    }

    Datum read_datum(CharStream& stream)
    {
        // TODO Reader: How should atoms, lists, comments, and abbreviations be read?
        skip_whitespace_and_comments(stream);
        int c = stream.peek();
        if(c == -1) {
            throw std::runtime_error("Unexpected EOF while reading datum");
        }
        if(c == '(' || c == '[') {
            // 列表 / 点对
            stream.get();
            return read_list(stream, c == '(' ? ')' : ']');
        } else if(c == '\'') { 
            //2. Quote
            stream.get();
            Datum d = read_datum(stream);
            Datum nil = Datum(NilAccessor::nil_datum());
            return Datum(std::make_shared<PairDatum>(std::make_pair(
                Datum(std::make_shared<SymbolDatum>("quote")),
                Datum(std::make_shared<PairDatum>(std::make_pair(d, nil)))
            )));
        } else if(c == '`') {
            stream.get();
            Datum d = read_datum(stream);
            Datum nil = Datum(NilAccessor::nil_datum());
            return Datum(std::make_shared<PairDatum>(std::make_pair(
                Datum(std::make_shared<SymbolDatum>("quasiquote")),
                Datum(std::make_shared<PairDatum>(std::make_pair(d, nil)))
            )));
        } else if(c == ',') {
            stream.get();
            if(stream.peek() == '@') {
                stream.get();
                Datum d = read_datum(stream);
                Datum nil = Datum(NilAccessor::nil_datum());
                return Datum(std::make_shared<PairDatum>(std::make_pair(
                    Datum(std::make_shared<SymbolDatum>("unquote-splicing")),
                    Datum(std::make_shared<PairDatum>(std::make_pair(d, nil)))
                )));
            }
            Datum d = read_datum(stream);
            Datum nil = Datum(NilAccessor::nil_datum());
            return Datum(std::make_shared<PairDatum>(std::make_pair(
                Datum(std::make_shared<SymbolDatum>("unquote")),
                Datum(std::make_shared<PairDatum>(std::make_pair(d, nil)))
            )));
        } else if(c == '"') {
            //3. 字符串
            stream.get();
            return read_string(stream);
        } 
        else {
            //4. #
            //5. 数字或符号
            std::string token = read_token(stream);
            
            if(token.empty()) {
                throw std::runtime_error("Empty token");
            }
            if(token == "#t") return Datum(std::make_shared<BooleanDatum>(true));
            if(token == "#f") return Datum(std::make_shared<BooleanDatum>(false));
            if(token.length() == 3 && token[0] == '#' && token[1] == '\\') {
                return Datum(std::make_shared<CharacterDatum>(token[2]));
            }
            if(token.length() == 2 && token[0] == '#' && token[1] == '\\') {
                int ch = stream.get();
                if(ch == -1) throw std::runtime_error("EOF after #\\");
                return Datum(std::make_shared<CharacterDatum>(static_cast<char>(ch)));
            }
            auto num_opt = Lexer::validNumber(token);
            if(num_opt.has_value()) {
                if(std::holds_alternative<int>(*num_opt)) {
                    return Datum(std::make_shared<IntegerDatum>(std::get<int>(*num_opt)));
                } else {
                    auto frac = std::get<std::pair<int, int>>(*num_opt);
                    return Datum(std::make_shared<RationalNumberDatum>(frac));
                }
            }

            if(Lexer::validSymbol(token)) {
                return Datum(std::make_shared<SymbolDatum>(token));
            }

            throw std::runtime_error("Invalid token: " + token);
        }
    }
}
