// main.c
#define SDL_MAIN_USE_CALLBACKS 1

#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

#ifdef __EMSCRIPTEN__
#include <SDL3/SDL_opengles2.h>
#else
#include <glad/glad.h>
#endif

#include <cglm/cglm.h>

static SDL_Window *window = NULL;
static SDL_GLContext glContext = NULL;

static GLuint rhombusVBO = 0, pentagonVBO = 0, hexagonVBO = 0, diskVBO = 0;
static int rhombusNum = 4, pentagonNum = 5, hexagonNum = 6, diskNum = 50;

static GLuint program = 0;
static GLint aPositionLocation = -1;
static GLint uColorLocation = -1;
static GLint uMvpMatrixLocation = -1;

static mat4 projViewMatrix;

// ---------- Shader helpers ----------
static GLuint compileShader(GLenum type, const char *source)
{
    GLuint shader = glCreateShader(type);
    glShaderSource(shader, 1, &source, NULL);
    glCompileShader(shader);

    GLint status = GL_FALSE;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &status);
    if (status != GL_TRUE)
    {
        char buffer[512];
        glGetShaderInfoLog(shader, sizeof(buffer), NULL, buffer);
        SDL_Log("Shader compile error: %s", buffer);
    }
    return shader;
}

static GLuint createProgram(const char *vertSrc, const char *fragSrc)
{
    GLuint vs = compileShader(GL_VERTEX_SHADER, vertSrc);
    GLuint fs = compileShader(GL_FRAGMENT_SHADER, fragSrc);
    GLuint prog = glCreateProgram();
    glAttachShader(prog, vs);
    glAttachShader(prog, fs);
    glLinkProgram(prog);

    GLint status = GL_FALSE;
    glGetProgramiv(prog, GL_LINK_STATUS, &status);
    if (status != GL_TRUE)
    {
        char buffer[512];
        glGetProgramInfoLog(prog, sizeof(buffer), NULL, buffer);
        SDL_Log("Program link error: %s", buffer);
    }

    glDeleteShader(vs);
    glDeleteShader(fs);
    return prog;
}

// ---------- VBO creation ----------
static GLuint createVBO(int numberOfVertices)
{
    /* We create a triangle fan: center + (numberOfVertices + 1) points to close the loop */
    int vertsCount = (numberOfVertices + 2) * 2; /* x,y per vertex */
    float *vertices = (float *)malloc(sizeof(float) * vertsCount);
    if (!vertices)
        return 0;

    const float PI = 3.14159265358979323846f;
    float radius = 1.0f;
    float angleStep = 2.0f * PI / (float)numberOfVertices;

    int idx = 0;
    /* center */
    vertices[idx++] = 0.0f;
    vertices[idx++] = 0.0f;

    for (int i = 0; i <= numberOfVertices; i++)
    {
        float angle = (float)i * angleStep;
        float x = radius * cosf(angle);
        float y = radius * sinf(angle);
        vertices[idx++] = x;
        vertices[idx++] = y;
    }

    GLuint vbo = 0;
    glGenBuffers(1, &vbo);
    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    glBufferData(GL_ARRAY_BUFFER, sizeof(float) * vertsCount, vertices, GL_STATIC_DRAW);

    free(vertices);
    return vbo;
}

// ---------- Shaders ----------
static const char *vertexShaderSource =
    "attribute vec2 aPosition;\n"
    "uniform mat4 uMvpMatrix;\n"
    "void main()\n"
    "{\n"
    "    gl_Position = uMvpMatrix * vec4(aPosition, 0.0, 1.0);\n"
    "}\n";

static const char *fragmentShaderSource =
    "#ifdef GL_ES\n"
    "precision mediump float;\n"
    "#endif\n"
    "uniform vec3 uColor;\n"
    "void main()\n"
    "{\n"
    "    gl_FragColor = vec4(uColor, 1.0);\n"
    "}\n";

// ---------- Utility types ----------
typedef struct
{
    float x, y;
} v2;
typedef struct
{
    float x, y, z;
} v3;

// ---------- Draw shape ----------
static void drawShape(const v2 pos, const v2 size, float angleDeg,
    const v3 color, GLuint vertPosBuffer, int numberOfVertices)
{
    mat4 model;
    glm_mat4_identity(model);

    /* translate */
    vec3 trans = { pos.x, pos.y, 0.0f };
    glm_translate(model, trans);

    /* rotate around Z (angle in radians) */
    float angleRad = glm_rad(angleDeg);
    glm_rotate_z(model, angleRad, model);

    /* scale */
    vec3 scalev = { size.x, size.y, 1.0f };
    glm_scale(model, scalev);

    mat4 mvp;
    glm_mat4_mul(projViewMatrix, model, mvp); /* mvp = projView * model */

    glUniformMatrix4fv(uMvpMatrixLocation, 1, GL_FALSE, (const GLfloat *)mvp);
    glUniform3fv(uColorLocation, 1, (const GLfloat *)&color.x);

    glBindBuffer(GL_ARRAY_BUFFER, vertPosBuffer);
    glVertexAttribPointer((GLuint)aPositionLocation, 2, GL_FLOAT, GL_FALSE, 0, (const void *)0);
    glEnableVertexAttribArray((GLuint)aPositionLocation);

    /* draw center + (numberOfVertices + 1) points */
    glDrawArrays(GL_TRIANGLE_FAN, 0, (GLsizei)(numberOfVertices + 2));
}

// -------------------- SDL Callbacks / App --------------------

SDL_AppResult SDL_AppInit(void **appState, int argc, char *argv[])
{
    if (!SDL_Init(SDL_INIT_VIDEO))
    {
        SDL_Log("Couldn't initialize SDL: %s", SDL_GetError());
        return SDL_APP_FAILURE;
    }

    SDL_GL_SetAttribute(SDL_GL_MULTISAMPLEBUFFERS, 1);
    SDL_GL_SetAttribute(SDL_GL_MULTISAMPLESAMPLES, 2);

    /* create window (centered, 350x350) */
    window = SDL_CreateWindow("SDL3 + OpenGL + cglm",
        350, 350, SDL_WINDOW_OPENGL);
    if (!window)
    {
        SDL_Log("Couldn't create window: %s", SDL_GetError());
        SDL_Quit();
        return SDL_APP_FAILURE;
    }

    glContext = SDL_GL_CreateContext(window);
    if (!glContext)
    {
        SDL_Log("Couldn't create glContext: %s", SDL_GetError());
        SDL_DestroyWindow(window);
        SDL_Quit();
        return SDL_APP_FAILURE;
    }

    SDL_GL_SetSwapInterval(1);

#ifdef _WIN32
    if (!gladLoadGL())
    {
        SDL_Log("Failed to load OpenGL functions");
        SDL_GL_DestroyContext(glContext);
        SDL_DestroyWindow(window);
        SDL_Quit();
        return SDL_APP_FAILURE;
    }
#endif

    glClearColor(0.2f, 0.2f, 0.2f, 1.f);

    /* create VBOs */
    rhombusVBO = createVBO(rhombusNum);
    pentagonVBO = createVBO(pentagonNum);
    hexagonVBO = createVBO(hexagonNum);
    diskVBO = createVBO(diskNum);

    /* program */
    program = createProgram(vertexShaderSource, fragmentShaderSource);
    glUseProgram(program);

    aPositionLocation = glGetAttribLocation(program, "aPosition");
    uColorLocation = glGetUniformLocation(program, "uColor");
    uMvpMatrixLocation = glGetUniformLocation(program, "uMvpMatrix");

    /* Projection and view (like glm::ortho + lookAt) */
    mat4 proj;
    glm_mat4_identity(proj);
    /* ortho(0..300, 0..300, note: top is 0, bottom 300) */
    glm_ortho(0.0f, 300.0f, 300.0f, 0.0f, 1.0f, -1.0f, proj);

    mat4 view;
    glm_mat4_identity(view);
    vec3 eye = { 0.0f, 0.0f, 1.0f };
    vec3 center = { 0.0f, 0.0f, 0.0f };
    vec3 up = { 0.0f, 1.0f, 0.0f };
    glm_lookat(eye, center, up, view);

    glm_mat4_mul(proj, view, projViewMatrix);

    return SDL_APP_CONTINUE;
}

SDL_AppResult SDL_AppEvent(void *appState, SDL_Event *event)
{
    if (event->type == SDL_EVENT_QUIT)
        return SDL_APP_SUCCESS;
    return SDL_APP_CONTINUE;
}

SDL_AppResult SDL_AppIterate(void *appState)
{
    glClear(GL_COLOR_BUFFER_BIT);

    /* Draw rhombus */
    drawShape((v2) { 200.0f, 70.0f }, (v2) { 50.0f, 50.0f }, 0.0f, (v3) { 1.0f, 0.0f, 0.0f },
        rhombusVBO, rhombusNum);

    /* Draw pentagon */
    drawShape((v2) { 80.0f, 150.0f }, (v2) { 30.0f, 30.0f }, 0.0f, (v3) { 0.0f, 1.0f, 0.0f },
        pentagonVBO, pentagonNum);

    /* Draw hexagon */
    drawShape((v2) { 150.0f, 150.0f }, (v2) { 30.0f, 30.0f }, 0.0f, (v3) { 0.0f, 1.0f, 0.0f },
        hexagonVBO, hexagonNum);

    /* Draw disk */
    drawShape((v2) { 150.0f, 230.0f }, (v2) { 50.0f, 50.0f }, 0.0f, (v3) { 0.8f, 0.8f, 1.0f },
        diskVBO, diskNum);

    SDL_GL_SwapWindow(window);
    return SDL_APP_CONTINUE;
}

void SDL_AppQuit(void *appState, SDL_AppResult result)
{
    if (rhombusVBO)
        glDeleteBuffers(1, &rhombusVBO);
    if (pentagonVBO)
        glDeleteBuffers(1, &pentagonVBO);
    if (hexagonVBO)
        glDeleteBuffers(1, &hexagonVBO);
    if (diskVBO)
        glDeleteBuffers(1, &diskVBO);
    if (program)
        glDeleteProgram(program);

    if (glContext)
    {
        SDL_GL_DestroyContext(glContext);
        glContext = NULL;
    }
    if (window)
    {
        SDL_DestroyWindow(window);
        window = NULL;
    }
    SDL_Quit();
}
