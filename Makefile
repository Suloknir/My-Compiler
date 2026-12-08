CXX = g++
CC = gcc
LEX = flex
YACC = bison
LD = gcc
CXXFLAGS = -std=c++23

ifeq ($(OS),Windows_NT)
	EXE = .exe
else
	EXE =
endif

TARGET = leks$(EXE)

.PHONY: all clean

all: $(TARGET)

$(TARGET):	def.tab.o lex.yy.o
	$(CXX) $(CXXFLAGS) lex.yy.o def.tab.o -o $(TARGET) -lstdc++exp

lex.yy.o:	lex.yy.c def.tab.hh
	$(CC) -c lex.yy.c

lex.yy.c: flex.l
	$(LEX) flex.l

def.tab.o:	def.tab.cc implementation.hpp
	$(CXX) -std=c++23 -c def.tab.cc

def.tab.cc:	def.yy
	$(YACC) -d def.yy

clean:
	rm -f *.o $(TARGET) def.tab.cc lex.yy.c def.tab.hh
