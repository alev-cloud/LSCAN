CXX = g++
CXXFLAGS = -O3 -std=c++17
OBJECTS = .obj/main.o .obj/Graph.o .obj/Utility.o

.PHONY: all clean

all: lscan

lscan: $(OBJECTS)
	$(CXX) $(LDFLAGS) $(OBJECTS) $(LDLIBS) -o $@

.obj/%.o: %.cpp | .obj
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -MMD -MP -c $< -o $@

.obj:
	mkdir -p $@

clean:
	rm -f $(OBJECTS) $(OBJECTS:.o=.d) lscan lscan.exe

-include $(OBJECTS:.o=.d)
