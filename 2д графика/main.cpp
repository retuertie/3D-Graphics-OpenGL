#include <glad/glad.h>
#include <GLFW/glfw3.h>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <vector>
#include <string>

const char* vShader = R"(
#version 330 core
layout (location = 0) in vec3 aPos;
layout (location = 1) in vec3 aNorm;
layout (location = 2) in vec2 aUV;
layout (location = 3) in vec3 aTang;

out vec3 FragPos;
out vec2 UV;
out mat3 TBN;
uniform mat4 mvp, model;

void main() {
    FragPos = vec3(model * vec4(aPos, 1.0));
    UV = aUV;
    mat3 nMat = mat3(transpose(inverse(model)));
    vec3 N = normalize(nMat * aNorm);
    vec3 T = normalize(nMat * aTang);
    TBN = mat3(T, cross(N, T), N); // Базис для карты нормалей
    gl_Position = mvp * vec4(aPos, 1.0);
})";

const char* fShader = R"(
#version 330 core
out vec4 FragColor;
in vec3 FragPos;
in vec2 UV;
in mat3 TBN;

uniform vec3 lPos[8], lCol[8], viewPos;
uniform int count;
uniform sampler2D diffMap, normMap;
uniform bool useNorm, isBulb;

void main() {
    if (isBulb) { FragColor = vec4(viewPos, 1.0); return; } // Лампочка просто светится

    vec3 N = useNorm ? normalize(TBN * (texture(normMap, UV).rgb * 2.0 - 1.0)) : normalize(TBN[2]);
    vec3 V = normalize(viewPos - FragPos);
    vec3 tex = texture(diffMap, UV).rgb;
    vec3 res = vec3(0.0);

    for (int i = 0; i < count; i++) {
        vec3 L = normalize(lPos[i] - FragPos);
        float d = length(lPos[i] - FragPos);
        float att = 1.0 / (1.0 + 0.2 * d + 0.2 * d * d); // Затухание света
        float diff = max(dot(N, L), 0.0);               // Диффузный свет
        float spec = pow(max(dot(V, reflect(-L, N)), 0.0), 32.0); // Блик Фонга
        res += (0.05 * tex + diff * tex + spec * 0.8) * lCol[i] * att * 1.4;
    }
    FragColor = vec4(res, 1.0);
})";

int count = 8;
bool useNorm = true, pause = false;
float yaw = 0.0f, pitch = 25.0f;

void key_cb(GLFWwindow* w, int key, int, int act, int) {
    if (act == GLFW_RELEASE) return;
    if (key == GLFW_KEY_ESCAPE) glfwSetWindowShouldClose(w, 1);
    if (key == GLFW_KEY_LEFT)  yaw -= 4.0f;
    if (key == GLFW_KEY_RIGHT) yaw += 4.0f;
    if (key == GLFW_KEY_UP && pitch < 80)   pitch += 3.0f;
    if (key == GLFW_KEY_DOWN && pitch > 10) pitch -= 3.0f;
    if (act == GLFW_PRESS) {
        if (key >= GLFW_KEY_1 && key <= GLFW_KEY_8) count = key - GLFW_KEY_0;
        if (key == GLFW_KEY_N) useNorm = !useNorm;
        if (key == GLFW_KEY_SPACE) pause = !pause;
    }
}

int main() {
    glfwInit();
    GLFWwindow* win = glfwCreateWindow(1280, 720, "Phong + NormalMap (8 Lights)", 0, 0);
    glfwMakeContextCurrent(win);
    glfwSetKeyCallback(win, key_cb);
    gladLoadGLLoader((GLADloadproc)glfwGetProcAddress);
    glEnable(GL_DEPTH_TEST);

    // 1. Компиляция одного универсального шейдера
    auto mkSh = [](GLenum t, const char* s) {
        unsigned int id = glCreateShader(t); glShaderSource(id, 1, &s, 0); glCompileShader(id); return id;
        };
    unsigned int prog = glCreateProgram(), vs = mkSh(GL_VERTEX_SHADER, vShader), fs = mkSh(GL_FRAGMENT_SHADER, fShader);
    glAttachShader(prog, vs); glAttachShader(prog, fs); glLinkProgram(prog);
    glUseProgram(prog);

    // 2. Генерация куба из 6 граней поворотами
    std::vector<float> v;
    glm::vec3 axes[6] = { { 0,0,0 },{ 0,3.1416f,0 },{ 0,1.5708f,0 },{ 0,-1.5708f,0 },{ -1.5708f,0,0 },{ 1.5708f,0,0 } };
    glm::vec2 quad[6] = { { -0.5f,-0.5f },{ 0.5f,-0.5f },{ 0.5f,0.5f },{ -0.5f,-0.5f },{ 0.5f,0.5f },{ -0.5f,0.5f } };
    for (auto a : axes) {
        glm::mat4 r = glm::rotate(glm::rotate(glm::mat4(1), a.x, { 1,0,0 }), a.y, { 0,1,0 });
        glm::vec3 n = r * glm::vec4(0, 0, 1, 0), t = r * glm::vec4(1, 0, 0, 0);
        for (auto q : quad) {
            glm::vec3 p = r * glm::vec4(q.x, q.y, 0.5f, 1);
            float d[] = { p.x,p.y,p.z, n.x,n.y,n.z, q.x + 0.5f,q.y + 0.5f, t.x,t.y,t.z };
            v.insert(v.end(), d, d + 11);
        }
    }
    unsigned int vao, vbo;
    glGenVertexArrays(1, &vao); glGenBuffers(1, &vbo);
    glBindVertexArray(vao); glBindBuffer(GL_ARRAY_BUFFER, vbo);
    glBufferData(GL_ARRAY_BUFFER, v.size() * 4, v.data(), GL_STATIC_DRAW);
    int sizes[] = { 3, 3, 2, 3 }, off = 0;
    for (int i = 0; i < 4; i++) {
        glVertexAttribPointer(i, sizes[i], GL_FLOAT, 0, 44, (void*)(off * 4));
        glEnableVertexAttribArray(i);
        off += sizes[i];
    }

    // 3. Процедурные текстуры 64x64 (цвет + карта нормалей с рельефом)
    unsigned char diff[64][64][3], norm[64][64][3];
    for (int y = 0; y < 64; y++)
        for (int x = 0; x < 64; x++) {
            bool edge = x < 4 || x > 59 || y < 4 || y > 59;
            diff[y][x][0] = diff[y][x][1] = diff[y][x][2] = edge ? 50 : 180;
            norm[y][x][0] = x < 6 ? 60 : (x > 57 ? 195 : 128);
            norm[y][x][1] = y < 6 ? 60 : (y > 57 ? 195 : 128);
            norm[y][x][2] = 240;
        }
    auto mkTex = [](int unit, void* data) {
        unsigned int id; glGenTextures(1, &id); glActiveTexture(GL_TEXTURE0 + unit);
        glBindTexture(GL_TEXTURE_2D, id);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, 64, 64, 0, GL_RGB, GL_UNSIGNED_BYTE, data);
        glGenerateMipmap(GL_TEXTURE_2D);
        };
    mkTex(0, diff); glUniform1i(glGetUniformLocation(prog, "diffMap"), 0);
    mkTex(1, norm); glUniform1i(glGetUniformLocation(prog, "normMap"), 1);

    glm::vec3 cols[8] = { { 1,.1,.1 },{ .1,1,.2 },{ .2,.4,1 },{ 1,.9,.1 },{ .9,.2,1 },{ .1,.9,1 },{ 1,.5,.1 },{ 1,1,1 } };
    glUniform3fv(glGetUniformLocation(prog, "lCol"), 8, &cols[0][0]);

    float t = 0, last = 0;
    while (!glfwWindowShouldClose(win)) {
        float now = (float)glfwGetTime();
        if (!pause) t += now - last;
        last = now;

        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        glm::vec3 cam(6 * cos(glm::radians(pitch)) * sin(glm::radians(yaw)), 6 * sin(glm::radians(pitch)), 6 * cos(glm::radians(pitch)) * cos(glm::radians(yaw)));
        glm::mat4 vp = glm::perspective(0.8f, 16.f / 9.f, 0.1f, 50.f) * glm::lookAt(cam, { 0,0.7f,0 }, { 0,1,0 });

        glm::vec3 lPos[8];
        for (int i = 0; i < 8; i++) {
            float a = t + i * 0.7854f;
            lPos[i] = { cos(a) * 2.2f, 1.1f + 0.4f * sin(t * 2 + i), sin(a) * 2.2f };
        }
        glUniform3fv(glGetUniformLocation(prog, "lPos"), 8, &lPos[0][0]);
        glUniform1i(glGetUniformLocation(prog, "count"), count);
        glUniform1i(glGetUniformLocation(prog, "useNorm"), useNorm);
        glUniform1i(glGetUniformLocation(prog, "isBulb"), 0);
        glUniform3fv(glGetUniformLocation(prog, "viewPos"), 1, &cam[0]);

        auto draw = [&](glm::mat4 m) {
            glUniformMatrix4fv(glGetUniformLocation(prog, "model"), 1, 0, &m[0][0]);
            glUniformMatrix4fv(glGetUniformLocation(prog, "mvp"), 1, 0, &(vp * m)[0][0]);
            glDrawArrays(GL_TRIANGLES, 0, 36);
            };

        draw(glm::scale(glm::translate(glm::mat4(1), { 0,-0.05f,0 }), { 8,0.1f,8 })); // Пол
        draw(glm::rotate(glm::translate(glm::mat4(1), { 0,1.1f,0 }), t * 0.6f, { 0.4f,1,0.2f })); // Куб

        glUniform1i(glGetUniformLocation(prog, "isBulb"), 1);
        for (int i = 0; i < count; i++) {
            glUniform3fv(glGetUniformLocation(prog, "viewPos"), 1, &cols[i][0]); // Передаем цвет лампы
            draw(glm::scale(glm::translate(glm::mat4(1), lPos[i]), glm::vec3(0.14f))); // Лампочка
        }

        glfwSwapBuffers(win);
        glfwPollEvents();
    }
    glfwTerminate();
}
