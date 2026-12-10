CXX      ?= g++
CXXFLAGS ?= -std=c++17 -O2 -Wall -Wextra

klad: klad.cpp levels.inc title.inc title_en.inc
	$(CXX) $(CXXFLAGS) -o $@ klad.cpp

clean:
	rm -f klad
