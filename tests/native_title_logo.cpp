#include "title_view.hpp"
#include <algorithm>
#include <chrono>
#include <cstring>
#include <iostream>
#include <thread>

namespace {
using namespace wa2;
struct Atlas {const char* name;unsigned width,height;};
constexpr Atlas atlases[]{
    {"T0000.tga",1280,856},{"T0100.tga",640,640},{"T0011.tga",752,448},
    {"T0020.tga",264,24},{"T0050.tga",408,24},{"T0101.tga",320,80},
    {"T0200.tga",288,320},{"T0201.tga",288,160},{"weather.tga",32,64},
};

void require(bool value,const char* reason){if(!value)throw std::runtime_error(reason);}

struct Bytes final : resource::Source {
    std::vector<std::uint8_t> data;
    std::uint64_t size() const override{return data.size();}
    void read_at(std::uint64_t pos,std::span<std::uint8_t> out) override {
        require(pos<=data.size() && out.size()<=data.size()-pos,"out-of-range read");
        std::copy_n(data.data()+pos,out.size(),out.data());
    }
};

void le(std::span<std::uint8_t> output,unsigned value){
    for(auto& byte:output){byte=std::uint8_t(value);value>>=8;}
}

std::shared_ptr<Bytes> title_bank(){
    auto source=std::make_shared<Bytes>();auto& data=source->data;
    data.resize(16+44*std::size(atlases));
    std::memcpy(data.data(),"KCAP",4);
    le(std::span(data).subspan(12,4),std::size(atlases));
    for(unsigned i=0;i<std::size(atlases);++i){
        const auto [name,w,h]=atlases[i];
        const auto offset=data.size();const unsigned size=18+w*h*3;
        auto record=std::span(data).subspan(16+i*44,44);
        std::memcpy(record.data()+4,name,std::strlen(name));
        le(record.subspan(36,4),unsigned(offset));le(record.subspan(40,4),size);
        data.resize(offset+size);
        auto image=std::span(data).subspan(offset,size);
        image[2]=2;le(image.subspan(12,2),w);le(image.subspan(14,2),h);
        image[16]=24;image[17]=32;
    }
    return source;
}
}

int main(){try{
    using namespace wa2;
    const auto source=title_bank();
    progress::State progress;
    {
        image::ImageStore images(resource::Archive::open(source));
        game::TitleView view([&](auto name){return images.request(name);},[]{return 1;});
        bool rejected=false;
        try {view.prepare({},progress);}
        catch(const image::Error& error){rejected=std::string_view(error.what()).ends_with("T0010.tga");}
        require(rejected,"automatic selection must not substitute for the missing standard logo");
    }

    image::ImageStore images(resource::Archive::open(source));
    game::TitleView view([&](auto name){return images.request(name);},[]{return 1;});
    view.prepare({},progress,game::TitleLogo::standalone);
    const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(4);
    for(auto phase=view.phase();phase!=game::TitlePhase::logo_in;phase=view.phase()){
        require(std::chrono::steady_clock::now()<deadline,"standalone logo did not load");
        view.update();std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    view.update();
    const auto sprites=view.sprites();
    const auto logo=std::find_if(sprites.begin(),sprites.end(),[](const auto& sprite){return sprite.layer==0x104e && sprite.order==2;});
    require(logo!=sprites.end(),"standalone title did not render a logo");
    const auto asset=images.describe(logo->image);
    require(asset && asset->member=="T0011.tga","standalone title did not render the standalone asset");
    std::cout<<"PASS standalone title logo without introductory content\n";
    return 0;
}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}}
