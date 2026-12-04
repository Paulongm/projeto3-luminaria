TARGET = projeto3

all: $(TARGET)

INC = -I. -Iluxor -I/opt/homebrew/include
LIB = -L. -L/opt/homebrew/lib

CPP = clang++
CPPFLAGS = -O2 -g -Wall -std=c++20 -DGL_SILENCE_DEPRECATION
OBJCFLAGS = -x objective-c -fno-objc-arc -I/opt/homebrew/include -DGLFW_EXPOSE_NATIVE_COCOA

LDFLAGS = -lwgpu_native -lglfw -lobjc -framework QuartzCore -framework Metal \
          -framework CoreVideo -framework IOKit -framework IOSurface -framework Cocoa

CORE_SRC = \
  wgpucontext.cpp \
  error.cpp \
  graphicsmath.cpp \
  wgslreflect.cpp \
  uniformbuffer.cpp \
  state.cpp \
  shader.cpp \
  pipeline.cpp \
  renderer.cpp \
  algorithm.cpp \
  node.cpp \
  scene.cpp \
  transform.cpp \
  camera2d.cpp \
  camera3d.cpp \
  arcball.cpp \
  light.cpp \
  pointlight.cpp \
  spotlight.cpp \
  directionallight.cpp \
  material.cpp \
  colormaterial.cpp \
  phongmaterial.cpp \
  textureset.cpp \
  texture.cpp \
  texcube.cpp \
  texdepth.cpp \
  sampler.cpp \
  clipplane.cpp \
  grid.cpp \
  triangle.cpp \
  cube.cpp \
  quad.cpp \
  sphere.cpp \
  square.cpp \
  skybox.cpp \
  mesh.cpp

CORE_SRC += lens.cpp

LUXOR_SRC = \
  luxor/linearinterpolator.cpp \
  luxor/cubicinterpolator.cpp \
  luxor/movement.cpp \
  luxor/animation.cpp \
  luxor/luxorengine.cpp \
  luxor/luxor.cpp

OBJ = $(CORE_SRC:.cpp=.o) $(LUXOR_SRC:.cpp=.o) main_projeto3.o glfw3webgpu.o

%.o: %.cpp
	$(CPP) $(INC) $(CPPFLAGS) -c $< -o $@

glfw3webgpu.o: glfw3webgpu.c
	clang $(OBJCFLAGS) -c $< -o $@

$(TARGET): $(OBJ) Makefile
	$(CPP) $(LIB) -o $@ $(OBJ) $(LDFLAGS)

run: $(TARGET)
	./$(TARGET)

bench: $(TARGET)
	./$(TARGET) --bench

clean:
	rm -f $(TARGET) $(OBJ)
