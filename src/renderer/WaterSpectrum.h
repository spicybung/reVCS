// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstdint>

struct CSpectralWaterSample {
    float height=0.0f;
    float displacementX=0.0f;
    float displacementY=0.0f;
    float slopeX=0.0f;
    float slopeY=0.0f;
    float jacobian=1.0f;
};

class CWaterSpectrum {
public:
    static constexpr int Width=32;
    static constexpr float WorldSize=96.0f;
    static constexpr float CellSize=WorldSize/Width;

    CWaterSpectrum() {
        uint32_t sequence=0x6f2a8b31u;
        const auto random=[&sequence]() {
            sequence^=sequence<<13;
            sequence^=sequence>>17;
            sequence^=sequence<<5;
            return (float(sequence>>8)+.5f)/16777216.0f;
        };
        for(auto& value:gaussian) {
            const float radius=std::sqrt(-2.0f*std::log(std::max(random(),.0000001f)));
            const float angle=6.28318530718f*random();
            value={radius*std::cos(angle),radius*std::sin(angle)};
        }
        update(0.0f,0.0f);
    }

    void update(float seconds,float wind) {
        if(!std::isfinite(seconds)||!std::isfinite(wind))return;
        const float strength=std::clamp(wind,0.0f,1.0f);
        const float speed=3.0f+11.0f*strength;
        const float largestWave=speed*speed/9.81f;
        float energy=0.0f;
        for(int row=0;row<Width;++row)for(int column=0;column<Width;++column) {
            const float kx=frequency(column),ky=frequency(row);
            const float squared=kx*kx+ky*ky;
            const size_t index=size_t(row)*Width+column;
            if(squared<.0000001f){initial[index]={};continue;}
            const float alignment=(kx*.878f+ky*.479f)/std::sqrt(squared);
            const float spectrum=std::exp(-1.0f/(squared*largestWave*largestWave))*
                (alignment*alignment+.08f)*std::exp(-squared*.65f)/(squared*squared);
            initial[index]=gaussian[index]*std::sqrt(spectrum*.5f);
            energy+=std::norm(initial[index]);
        }
        const float rms=.045f+.29f*strength;
        const float normalization=rms*float(Width*Width)/std::sqrt(std::max(2.0f*energy,.00000001f));
        for(int row=0;row<Width;++row)for(int column=0;column<Width;++column) {
            const size_t index=size_t(row)*Width+column;
            const size_t opposite=size_t((Width-row)%Width)*Width+(Width-column)%Width;
            const float kx=frequency(column),ky=frequency(row);
            const float magnitude=std::hypot(kx,ky);
            const float omega=std::sqrt(9.81f*magnitude*(1.0f+.000074f*magnitude*magnitude));
            const float phase=std::fmod(seconds*omega,6.28318530718f);
            const Complex rotation(std::cos(phase),std::sin(phase));
            heightField[index]=normalization*(initial[index]*rotation+std::conj(initial[opposite])*std::conj(rotation));
            const float inverse=magnitude>.00001f?1.0f/magnitude:0.0f;
            const float horizontalScale=1.15f+.65f*strength;
            displacementX[index]=heightField[index]*Complex(0.0f,column==Width/2?0.0f:-kx*inverse*horizontalScale);
            displacementY[index]=heightField[index]*Complex(0.0f,row==Width/2?0.0f:-ky*inverse*horizontalScale);
        }
        inverseTransform(heightField);
        inverseTransform(displacementX);
        inverseTransform(displacementY);
        for(int row=0;row<Width;++row)for(int column=0;column<Width;++column) {
            const size_t index=size_t(row)*Width+column;
            const size_t west=size_t(row)*Width+(column+Width-1)%Width;
            const size_t east=size_t(row)*Width+(column+1)%Width;
            const size_t south=size_t((row+Width-1)%Width)*Width+column;
            const size_t north=size_t((row+1)%Width)*Width+column;
            auto& value=surface[index];
            value.height=heightField[index].real();
            value.displacementX=displacementX[index].real();
            value.displacementY=displacementY[index].real();
            const float dxx=(displacementX[east].real()-displacementX[west].real())/(2.0f*CellSize);
            const float dxy=(displacementX[north].real()-displacementX[south].real())/(2.0f*CellSize);
            const float dyx=(displacementY[east].real()-displacementY[west].real())/(2.0f*CellSize);
            const float dyy=(displacementY[north].real()-displacementY[south].real())/(2.0f*CellSize);
            value.jacobian=(1.0f+dxx)*(1.0f+dyy)-dxy*dyx;
            const float hx=(heightField[east].real()-heightField[west].real())/(2.0f*CellSize);
            const float hy=(heightField[north].real()-heightField[south].real())/(2.0f*CellSize);
            const float inverseJacobian=1.0f/std::max(value.jacobian,.25f);
            value.slopeX=((1.0f+dyy)*hx-dyx*hy)*inverseJacobian;
            value.slopeY=((1.0f+dxx)*hy-dxy*hx)*inverseJacobian;
            pixels[index*4]=encodeSigned(value.slopeX);
            pixels[index*4+1]=encodeSigned(value.slopeY);
            pixels[index*4+2]=uint8_t(std::lround(std::clamp(value.jacobian*.5f,0.0f,1.0f)*255.0f));
            pixels[index*4+3]=encodeSigned(value.height*.5f);
        }
    }

    CSpectralWaterSample sample(float x,float y) const {
        if(!std::isfinite(x)||!std::isfinite(y))return {};
        float sx=x/CellSize,sy=y/CellSize;
        sx-=std::floor(sx/Width)*Width;
        sy-=std::floor(sy/Width)*Width;
        const int column=int(sx),row=int(sy);
        const float tx=sx-column,ty=sy-row;
        const auto& southwest=surface[size_t(row)*Width+column];
        const auto& southeast=surface[size_t(row)*Width+(column+1)%Width];
        const auto& northwest=surface[size_t((row+1)%Width)*Width+column];
        const auto& northeast=surface[size_t((row+1)%Width)*Width+(column+1)%Width];
        const auto blend=[&](float CSpectralWaterSample::*component) {
            return (southwest.*component*(1.0f-tx)+southeast.*component*tx)*(1.0f-ty)+
                   (northwest.*component*(1.0f-tx)+northeast.*component*tx)*ty;
        };
        return {blend(&CSpectralWaterSample::height),
            blend(&CSpectralWaterSample::displacementX),blend(&CSpectralWaterSample::displacementY),
            blend(&CSpectralWaterSample::slopeX),blend(&CSpectralWaterSample::slopeY),
            blend(&CSpectralWaterSample::jacobian)};
    }

    const std::array<uint8_t,Width*Width*4>& image() const {return pixels;}
    const std::array<CSpectralWaterSample,Width*Width>& samples() const {return surface;}

private:
    using Complex=std::complex<float>;
    using Field=std::array<Complex,Width*Width>;

    static float frequency(int index) {
        return float(index<Width/2?index:index-Width)*(6.28318530718f/WorldSize);
    }

    static uint8_t encodeSigned(float value) {
        return uint8_t(std::lround(128.0f+std::clamp(value,-1.0f,1.0f)*127.0f));
    }

    static void inverseLine(std::array<Complex,Width>& line) {
        for(unsigned index=1,reversed=0;index<Width;++index) {
            unsigned bit=Width/2;
            while(reversed&bit){reversed^=bit;bit>>=1;}
            reversed^=bit;
            if(index<reversed)std::swap(line[index],line[reversed]);
        }
        for(unsigned length=2;length<=Width;length*=2) {
            const float angle=6.28318530718f/float(length);
            const Complex step(std::cos(angle),std::sin(angle));
            for(unsigned first=0;first<Width;first+=length) {
                Complex rotation(1.0f,0.0f);
                for(unsigned index=0;index<length/2;++index) {
                    const Complex even=line[first+index];
                    const Complex odd=line[first+index+length/2]*rotation;
                    line[first+index]=even+odd;
                    line[first+index+length/2]=even-odd;
                    rotation*=step;
                }
            }
        }
        for(auto& value:line)value/=float(Width);
    }

    static void inverseTransform(Field& field) {
        std::array<Complex,Width> line;
        for(int row=0;row<Width;++row) {
            for(int column=0;column<Width;++column)line[size_t(column)]=field[size_t(row)*Width+column];
            inverseLine(line);
            for(int column=0;column<Width;++column)field[size_t(row)*Width+column]=line[size_t(column)];
        }
        for(int column=0;column<Width;++column) {
            for(int row=0;row<Width;++row)line[size_t(row)]=field[size_t(row)*Width+column];
            inverseLine(line);
            for(int row=0;row<Width;++row)field[size_t(row)*Width+column]=line[size_t(row)];
        }
    }

    Field gaussian{},initial{},heightField{},displacementX{},displacementY{};
    std::array<CSpectralWaterSample,Width*Width> surface{};
    std::array<uint8_t,Width*Width*4> pixels{};
};
