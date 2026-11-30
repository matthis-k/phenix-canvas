#pragma once
#include "canvas_app.h"
#include <QQuickItem>
#include <QQuickWindow>
#include <QSGTexture>
#include <QImage>
#include <cmath>
#include <cstdint>
#include <QSGGeometryNode>
#include <QSGOpacityNode>
#include <QRectF>
#include <algorithm>
#include <QSGTransformNode>
#include <QMatrix4x4>
#include <memory>
#include <vector>
#include <QSGMaterial>
#include <QSGMaterialShader>
#include <QVector>
#include <cstring>
#include <limits>

// Shared repeatable paper field. Generate once on the CPU, not per
// fragment or per stroke. The texture is periodic over 256 grain cells,
// with two independently seeded, smoothly interpolated lattice scales.
// No atlas: the paper-coordinate sampling needs repeat and mipmaps.
inline std::shared_ptr<QSGTexture> makeContactPaperTexture(QQuickWindow *window){
    static const QImage field=[]{
        constexpr int size=1024;
        QImage image(size,size,QImage::Format_RGB32);
        auto hash=[](int x,int y,int period,uint32_t seed){
            uint32_t v=uint32_t(x%period)*0x9e3779b9u ^ uint32_t(y%period)*0x85ebca6bu ^ seed;
            v^=v>>16;v*=0x7feb352du;v^=v>>15;v*=0x846ca68bu;v^=v>>16;
            return float(v>>8)*(1.f/16777215.f);
        };
        auto noise=[&](float x,float y,int period,uint32_t seed){
            const int ix=int(x),iy=int(y);
            float u=x-ix,v=y-iy;
            u=u*u*(3.f-2.f*u);v=v*v*(3.f-2.f*v);
            const float a=hash(ix,iy,period,seed),b=hash(ix+1,iy,period,seed);
            const float c=hash(ix,iy+1,period,seed),d=hash(ix+1,iy+1,period,seed);
            return (a+(b-a)*u)*(1.f-v)+(c+(d-c)*u)*v;
        };
        for(int y=0;y<size;++y){
            auto *row=reinterpret_cast<QRgb*>(image.scanLine(y));
            for(int x=0;x<size;++x){
                const float u=(x+.5f)/size,v=(y+.5f)/size;
                const float relief=.72f*noise(u*187.f,v*187.f,187,0x42a19u)
                    +.28f*noise(u*427.f,v*427.f,427,0x531deu);
                const int q=qBound(0,int(relief*255.f+.5f),255);
                row[x]=qRgb(q,q,q);
            }
        }
        return image;
    }();
    QQuickWindow::CreateTextureOptions options(QQuickWindow::TextureHasMipmaps);
    options.setFlag(QQuickWindow::TextureIsOpaque);
    std::shared_ptr<QSGTexture> texture(window->createTextureFromImage(field,options));
    if(texture){
        texture->setFiltering(QSGTexture::Linear);
        texture->setMipmapFiltering(QSGTexture::Linear);
        texture->setHorizontalWrapMode(QSGTexture::Repeat);
        texture->setVerticalWrapMode(QSGTexture::Repeat);
    }
    return texture;
}

// Generic Qt adapter for swept-contact shader geometry. Plugin-specific
// pressure, tilt, and material policy is evaluated by Rust.
class TexturedMeshShader final : public QSGMaterialShader {
public:
    TexturedMeshShader(){
        setShaderFileName(VertexStage,QStringLiteral(":/canvas/shaders/contact.vert.qsb"));
        setShaderFileName(FragmentStage,QStringLiteral(":/canvas/shaders/contact.frag.qsb"));
    }
    void updateSampledImage(RenderState &state,int binding,QSGTexture **texture,QSGMaterial *material,QSGMaterial *) override;
    bool updateUniformData(RenderState &state,QSGMaterial *,QSGMaterial *) override{
        auto *data=state.uniformData();
        if(data->size()<68)return false;
        const auto matrix=state.combinedMatrix();
        std::memcpy(data->data(),matrix.constData(),64);
        const float opacity=state.opacity();
        std::memcpy(data->data()+64,&opacity,4);
        return true;
    }
};
class TexturedMeshMaterial final : public QSGMaterial {
public:
    explicit TexturedMeshMaterial(std::shared_ptr<QSGTexture> texture):paper(std::move(texture)){
        setFlag(Blending,true);
        // The grain is anchored in the original paper coordinates.
        // Qt must not pretransform positions before the shader sees them.
        setFlag(RequiresFullMatrix,true);
    }
    std::shared_ptr<QSGTexture> paper;
    int compare(const QSGMaterial *other) const override{
        const auto a=paper->comparisonKey(),b=static_cast<const TexturedMeshMaterial*>(other)->paper->comparisonKey();
        return a<b?-1:a>b?1:0;
    }
    QSGMaterialType *type() const override{static QSGMaterialType type;return &type;}
    QSGMaterialShader *createShader(QSGRendererInterface::RenderMode) const override{return new TexturedMeshShader;}
};
inline void TexturedMeshShader::updateSampledImage(RenderState &state,int binding,QSGTexture **texture,QSGMaterial *material,QSGMaterial *){
    if(binding!=1)return;
    auto *paper=static_cast<TexturedMeshMaterial*>(material)->paper.get();
    paper->commitTextureOperations(state.rhi(),state.resourceUpdateBatch());
    *texture=paper;
}
// A scene-owned mesh node retains the upload when only its transform changes.
class TexturedContactNode final : public QSGTransformNode {
public:
    // Immutable Rust allocation shared across GUI and scene graph
    // lifetimes. The borrowed view is valid as long as its owner lives.
    using Mesh=CanvasContactChunk;
    struct Chunks{
        size_t contacts=0;
        std::vector<std::shared_ptr<const Mesh>> meshes;
    };
    size_t sync(std::shared_ptr<const Chunks> chunks,const QTransform &transform,const std::shared_ptr<QSGTexture> &paper,const QRectF &viewport,bool cull){
        setMatrix(QMatrix4x4(transform));
        static const QSGGeometry::Attribute attributes[]={
            QSGGeometry::Attribute::create(0,2,QSGGeometry::FloatType,true),
            QSGGeometry::Attribute::create(1,3,QSGGeometry::FloatType),
            QSGGeometry::Attribute::create(2,4,QSGGeometry::FloatType),
            QSGGeometry::Attribute::create(3,4,QSGGeometry::FloatType),
            QSGGeometry::Attribute::create(4,4,QSGGeometry::FloatType)
        };
        static const QSGGeometry::AttributeSet layout={5,sizeof(CanvasTexturedVertex),attributes};
        size_t keep=0;
        if(m_chunks)while(keep<m_chunks->meshes.size()&&keep<chunks->meshes.size()&&m_chunks->meshes[keep]==chunks->meshes[keep])++keep;
        while(m_nodes.size()>chunks->meshes.size()){
            auto *node=m_nodes.back().gate;removeChildNode(node);delete node;m_nodes.pop_back();
        }
        for(size_t i=keep;i<chunks->meshes.size();++i){
            const auto mesh=canvas_contact_chunk_view(chunks->meshes[i].get());
            QSGGeometryNode *node=nullptr;
            bool allocated=true;
            if(i<m_nodes.size()){
                // The live suffix usually changes on every input frame;
                // preserve the node/material and resize only when needed.
                node=m_nodes[i].geometry;
                allocated=node->geometry()->vertexCount()!=int(mesh.vertex_count)||node->geometry()->indexCount()!=int(mesh.index_count);
                if(allocated)
                    node->geometry()->allocate(int(mesh.vertex_count),int(mesh.index_count));
            }else{
                node=new QSGGeometryNode;
                node->setGeometry(new QSGGeometry(layout,int(mesh.vertex_count),int(mesh.index_count),QSGGeometry::UnsignedShortType));
                node->setFlag(QSGNode::OwnsGeometry);
                node->setMaterial(new TexturedMeshMaterial(paper));
                node->setFlag(QSGNode::OwnsMaterial);
                node->geometry()->setDrawingMode(QSGGeometry::DrawTriangles);
                node->geometry()->setVertexDataPattern(QSGGeometry::StaticPattern);
                node->geometry()->setIndexDataPattern(QSGGeometry::StaticPattern);
                auto *gate=new QSGOpacityNode;
                gate->appendChildNode(node);appendChildNode(gate);
                m_nodes.push_back({gate,node,{}});
            }
            if(mesh.vertex_count)std::memcpy(node->geometry()->vertexData(),mesh.vertices,mesh.vertex_count*sizeof(CanvasTexturedVertex));
            node->geometry()->markVertexDataDirty();
            // Reuse topology when the core returns the same immutable
            // index view. Never infer topology from brush-specific data.
            const auto prior=(!allocated&&m_chunks&&i<m_chunks->meshes.size())
                ?canvas_contact_chunk_view(m_chunks->meshes[i].get()):CanvasContactChunkView{};
            if(allocated||prior.indices!=mesh.indices||prior.index_count!=mesh.index_count){
                if(mesh.index_count)std::memcpy(node->geometry()->indexData(),mesh.indices,mesh.index_count*sizeof(uint16_t));
                node->geometry()->markIndexDataDirty();
            }
            node->markDirty(QSGNode::DirtyGeometry);
            // Derive conservative paint bounds from the actual mesh, not
            // from plugin metadata or the sample centerline.
            QRectF bounds;
            if(mesh.vertex_count){
                double x0=mesh.vertices[0].position[0],x1=x0;
                double y0=mesh.vertices[0].position[1],y1=y0;
                for(size_t v=1;v<mesh.vertex_count;++v){
                    const auto &p=mesh.vertices[v].position;
                    x0=std::min(x0,double(p[0]));x1=std::max(x1,double(p[0]));
                    y0=std::min(y0,double(p[1]));y1=std::max(y1,double(p[1]));
                }
                bounds=QRectF(QPointF(x0,y0),QPointF(x1,y1));
            }
            m_nodes[i].bounds=bounds;
        }
        m_chunks=std::move(chunks);
        size_t hidden=0;
        for(auto &entry:m_nodes){
            const auto b=transform.mapRect(entry.bounds).adjusted(-2,-2,2,2);
            const bool finite=std::isfinite(b.left())&&std::isfinite(b.top())&&std::isfinite(b.right())&&std::isfinite(b.bottom());
            const bool visible=!cull||!transform.isAffine()||!finite||b.intersects(viewport);
            entry.gate->setOpacity(visible?1.:0.);
            if(!visible)++hidden;
        }
        return hidden;
    }
private:
    struct Entry{QSGOpacityNode *gate;QSGGeometryNode *geometry;QRectF bounds;};
    std::vector<Entry> m_nodes;
    std::shared_ptr<const Chunks> m_chunks;
};
class TexturedMeshItem final : public QQuickItem {
public:
    explicit TexturedMeshItem(QQuickItem *parent=nullptr):QQuickItem(parent){setFlag(ItemHasContents,true);}
    bool appendPayload(const QByteArray &payload){
        auto *mesh=canvas_textured_mesh(payload.constData());
        if(!mesh)return false;
        size_t count=0;const auto *v=canvas_textured_vertices(mesh,&count);
        if(count>size_t(std::numeric_limits<int>::max()-vertices.size())){
            canvas_textured_free(mesh);return false;
        }
        const auto offset=vertices.size();
        vertices.resize(offset+qsizetype(count));
        if(count)std::memcpy(vertices.data()+offset,v,count*sizeof(CanvasTexturedVertex));
        canvas_textured_free(mesh);
        update();return true;
    }
protected:
    QSGNode *updatePaintNode(QSGNode *old,UpdatePaintNodeData *) override{
        static const QSGGeometry::Attribute attributes[]={
            QSGGeometry::Attribute::create(0,2,QSGGeometry::FloatType,true),
            QSGGeometry::Attribute::create(1,3,QSGGeometry::FloatType),
            QSGGeometry::Attribute::create(2,4,QSGGeometry::FloatType),
            QSGGeometry::Attribute::create(3,4,QSGGeometry::FloatType),
            QSGGeometry::Attribute::create(4,4,QSGGeometry::FloatType)
        };
        static const QSGGeometry::AttributeSet layout={5,sizeof(CanvasTexturedVertex),attributes};
        auto *node=static_cast<QSGGeometryNode *>(old);
        if(!node){
            auto paper=makeContactPaperTexture(window());
            if(!paper)return nullptr;
            node=new QSGGeometryNode;
            node->setGeometry(new QSGGeometry(layout,0));
            node->setFlag(QSGNode::OwnsGeometry);
            node->setMaterial(new TexturedMeshMaterial(std::move(paper)));
            node->setFlag(QSGNode::OwnsMaterial);
            node->geometry()->setDrawingMode(QSGGeometry::DrawTriangles);
        }
        node->geometry()->allocate(int(vertices.size()));
        if(!vertices.isEmpty())std::memcpy(node->geometry()->vertexData(),vertices.constData(),size_t(vertices.size())*sizeof(CanvasTexturedVertex));
        node->markDirty(QSGNode::DirtyGeometry);
        return node;
    }
private:
    QVector<CanvasTexturedVertex> vertices;
};
