# 编译器设置
CXX := g++
CXXFLAGS := -std=c++20 -pthread 
LDFLAGS = -ljsoncpp -lpthread -lyaml-cpp

# 自动查找所有源文件
SOURCES := $(shell find . -name '*.cpp' -or -name '*.cxx' -or -name '*.cc' -or -name '*.c++')
OBJECTS := $(SOURCES:.cpp=.o)
DEPENDS := $(SOURCES:.cpp=.d)

# 最终可执行文件名
TARGET := test

# 默认目标
all:$(TARGET)

# 链接目标文件生成可执行文件
$(TARGET): $(OBJECTS)
	$(CXX) $^ -o $@ $(LDFLAGS)

# 编译每个源文件为目标文件
%.o: %.cpp
	$(CXX) $(CXXFLAGS)  -c $< -o $@

# 包含自动生成的依赖关系
-include $(DEPENDS)

# 清理生成的文件
clean:
	rm -f $(TARGET) $(OBJECTS) $(DEPENDS)

.PHONY: all clean