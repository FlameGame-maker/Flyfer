#include "pch.h"
#include "Graphics/GraphicsTools/interface/MapHelper.hpp"

#if PLATFORM_WIN32
	#include "Graphics/GraphicsEngineD3D12/interface/EngineFactoryD3D12.h"
	#include "Graphics/GraphicsEngineD3D11/interface/EngineFactoryD3D11.h"
#endif
#if defined(__WXGTK__)
	#include <gdk/gdkx.h>
	#include <gtk/gtk.h>
#endif

#include <string>
#include "Core/StlReaderHandler.hpp"
#include "Operations/Orientation.hpp"
#include "Core/StlWriterProvider.hpp"

using float3 = Diligent::float3;
using float4 = Diligent::float4;
using float4x4 = Diligent::float4x4;


//Uniform buffers require 4 byte memory alignment
struct alignas(16) Constants {
	float4x4 WorldView;
	float4x4 Proj;
	int ReversedWindingOrder;
	float3 Padding;
};
constexpr size_t a = sizeof(Constants);

bool determineHandednessChange(const float4x4& mat) {
	float3 row1 = { mat.m00, mat.m01, mat.m02 };
	float3 row2 = { mat.m10, mat.m11, mat.m12 };
	float3 row3 = { mat.m20, mat.m21, mat.m22 };

	return Diligent::dot(row1, Diligent::cross(row2, row3)) < 0.f;
}

float3 getRotationAngles(const float4x4& mat) {
	//x = yaw, y = pitch, z = roll
	float3 angles;

	float r11 = mat.m11; float r12 = mat.m12; float r13 = mat.m13;
	float r21 = mat.m21; float r22 = mat.m22; float r23 = mat.m23;
	float r31 = mat.m31; float r32 = mat.m32; float r33 = mat.m33;

	//Handle Gimbal Lock singularity where sin(pitch) is close to 1 or -1
	if (std::fabs(r31) < 0.99999f) {
		angles.x = -std::atan2(r31, r33);
		angles.y = std::asin(r32);
		angles.z = -std::atan2(r12, r22);
	} else {
		//Gimbal lock occurred: roll and yaw are dependent
		angles.x = 0.f;
		if (r31 < 0.f) {
			angles.y = Diligent::PI_F / 2.f;
			angles.z = std::atan2(r13, r23);
		} else {
			angles.y = -Diligent::PI_F / 2.f;
			angles.z = -std::atan2(r13, r23);
		}
	}

	return angles;
}

float4x4 createLookAtLH(const float3& eye, const float3& target, const float3& up) {
	float3 zAxis = normalize(target - eye);
	float3 xAxis = normalize(cross(up, zAxis));
	float3 yAxis = cross(zAxis, xAxis);

	return float4x4{
		xAxis.x,          yAxis.x,          zAxis.x,          0.f,
		xAxis.y,          yAxis.y,          zAxis.y,          0.f,
		xAxis.z,          yAxis.z,          zAxis.z,          0.f,
	   -dot(xAxis, eye), -dot(yAxis, eye), -dot(zAxis, eye),  1.f
	};
}


void swapYZ(std::vector<float>& meshCoords) {
	for (size_t i = 0; i + 2 < meshCoords.size(); i += 3) {
		std::swap(meshCoords[i + 1], meshCoords[i + 2]);
	}
}

void centerBoundingBox(std::vector<float>& meshCoords) {
	float minX = std::numeric_limits<float>::max();
	float minY = std::numeric_limits<float>::max();
	float minZ = std::numeric_limits<float>::max();
	float maxX = std::numeric_limits<float>::lowest();
	float maxY = std::numeric_limits<float>::lowest();

	for (size_t i = 0; i + 2 < meshCoords.size(); i += 3) {
		minX = std::min(minX, meshCoords[i]);
		minY = std::min(minY, meshCoords[i + 1]);
		minZ = std::min(minZ, meshCoords[i + 2]);
		maxX = std::max(maxX, meshCoords[i]);
		maxY = std::max(maxY, meshCoords[i + 1]);
	}

	float offsetX = (maxX + minX) / 2.f;
	float offsetY = (maxY + minY) / 2.f;

	for (size_t i = 0; i + 2 < meshCoords.size(); i += 3) {
		meshCoords[i] -= offsetX;
		meshCoords[i + 1] -= offsetY;
		meshCoords[i + 2] -= minZ;
	}
}


class wxDiligentCanvas : public wxControl {
public:
	wxDiligentCanvas(wxWindow* parent, wxWindowID id = wxID_ANY)
		: wxControl(parent, id, wxDefaultPosition, wxDefaultSize, wxBORDER_NONE) {
		//Prevent native background erasure to avoid flickering
		SetBackgroundStyle(wxBG_STYLE_PAINT);

		InitDiligent();
		CreatePipelineAndGeometry();

		Bind(wxEVT_KEY_DOWN, &wxDiligentCanvas::OnKeyPress, this);
		Bind(wxEVT_MOUSEWHEEL, &wxDiligentCanvas::OnMouseWheel, this);
		Bind(wxEVT_LEFT_DOWN, &wxDiligentCanvas::OnMouseLeftDown, this);
		Bind(wxEVT_RIGHT_DOWN, &wxDiligentCanvas::OnMouseRightDown, this);
		Bind(wxEVT_MOTION, &wxDiligentCanvas::OnMouseMove, this);
		Bind(wxEVT_DROP_FILES, &wxDiligentCanvas::OnFileDrop, this);
		Bind(wxEVT_PAINT, &wxDiligentCanvas::OnPaint, this);
		Bind(wxEVT_SIZE, &wxDiligentCanvas::OnSize, this);
		Bind(wxEVT_ERASE_BACKGROUND, [](wxEraseEvent&) { /* Suppress */ });

		m_timer = new wxTimer(this);
		Bind(wxEVT_TIMER, [this](wxTimerEvent&) {
			//Request paint without erasing background
			Refresh(false);
		});
		//16 miliseconds timer results in 62-63 FPS
		//TODO: Determine screen refresh rate and modify timer accordingly
		m_timer->Start(16);

		DragAcceptFiles(true);

		updateViewRotation(m_lastMouseCoordsLeftX, m_lastMouseCoordsLeftY);

		//Only the creation of debug window have to be locked behind macro check
		//When wxLog doesn't have any active target set, debug logs will just be omitted
#ifdef FLYFER_DEBUG
		wxLogWindow* logWindow = new wxLogWindow(nullptr, "Debug window", true);
		wxLog::SetActiveTarget(logWindow);
		wxLogDebug("Initilized debug window.");
#endif
	}

	~wxDiligentCanvas() override
	{
		if (m_timer)
		{
			m_timer->Stop();
			delete m_timer;
		}
	}

private:
	Diligent::RefCntAutoPtr<Diligent::IRenderDevice> m_pDevice;
	Diligent::RefCntAutoPtr<Diligent::IDeviceContext> m_pImmediateContext;
	Diligent::RefCntAutoPtr<Diligent::ISwapChain> m_pSwapChain;
	Diligent::RefCntAutoPtr<Diligent::IPipelineState> m_pPSO;
	Diligent::RefCntAutoPtr<Diligent::IShaderResourceBinding> m_pSRB;
	Diligent::RefCntAutoPtr<Diligent::IBuffer> m_pCubeVertexBuffer;
	Diligent::RefCntAutoPtr<Diligent::IBuffer> m_pCubeIndexBuffer;
	Diligent::RefCntAutoPtr<Diligent::IBuffer> m_pVSConstants;
	Diligent::RefCntAutoPtr<Diligent::IShader> m_pVS, m_pPS;

	wxTimer* m_timer = nullptr;
	const float m_radius = 50.f;
	float3 m_viewTranslation = float3(0.f, 0.f, 0.f);
	float4x4 m_view = float4x4::Translation(0.f, 0.f, m_radius);
	float m_fov = atanf(-Diligent::PI_F / 2.f) + Diligent::PI_F / 2.f;
	float m_wheelRotation = 0.f;
	bool m_isRightDepressed = false;
	wxCoord m_lastMouseCoordsRightX = 1, m_lastMouseCoordsRightY = 1;
	wxCoord m_lastMouseCoordsLeftX = 1, m_lastMouseCoordsLeftY = 1;
	float3 m_target = float3(0.f, 0.f, 0.f);
	const float m_pitchMax = Diligent::PI_F / 2.f - Diligent::PI_F / 180.f;
	float m_yaw = 0.f, m_pitch = 0;
	bool m_shadersInitialized = false, m_psoInitialized = false, m_vsConstantsInitialized = false;
	float4x4 m_rotMat = float4x4::Identity();
	float4x4 m_posMat = float4x4::Identity();

	std::vector<float> coords = { 0.f }, normals = { 0.f };
	std::vector<unsigned int> tris = { 0 }, solids = { 0 };

	Diligent::NativeWindow GetPlatformNativeWindow() {
		Diligent::NativeWindow nativeWnd;
		#if defined(__WXMSW__)
				nativeWnd.hWnd = (HWND)GetHWND();
		#elif defined(__WXMAC__)
				nativeWnd.pNSView = GetHandle();
		#elif defined(__WXGTK__)
				GdkWindow* gdkWnd = gtk_widget_get_window(GetHandle());
				nativeWnd.WindowId = GDK_WINDOW_XID(gdkWnd);
		#endif
		return nativeWnd;
	}

	void InitDiligent() {
		Diligent::SwapChainDesc SCDesc;
		SCDesc.ColorBufferFormat = Diligent::TEX_FORMAT_RGBA8_UNORM;
		SCDesc.DepthBufferFormat = Diligent::TEX_FORMAT_D32_FLOAT; // Mandatory for 3D Slicing/Viewer
		SCDesc.Usage = Diligent::SWAP_CHAIN_USAGE_RENDER_TARGET;

		Diligent::NativeWindow nativeWnd = GetPlatformNativeWindow();

#if PLATFORM_WIN32
			auto* GetEngineFactory = Diligent::GetEngineFactoryD3D12();
			Diligent::EngineD3D12CreateInfo EngineCI;
			std::cout << "Initializng";
	#ifdef FLYFER_DEBUG
			EngineCI.EnableValidation = true;
	#endif
			GetEngineFactory->CreateDeviceAndContextsD3D12(EngineCI, &m_pDevice, &m_pImmediateContext);
			GetEngineFactory->CreateSwapChainD3D12(m_pDevice, m_pImmediateContext, SCDesc, Diligent::FullScreenModeDesc{}, nativeWnd, &m_pSwapChain);
#endif
	}

	bool createShaders(const Diligent::Char* vertexFilename, const Diligent::Char* pixelFilename) {
		Diligent::IEngineFactory* pEngineFactory = m_pDevice->GetEngineFactory();
		//Beacuse searchDirectories resolved relative to working directiory during compilation and to executable's directory when it is launched
		//Both src/Shaders and ./Shaders have to be searched
		const auto* searchDirectories = "src//Shaders;Shaders;";
		Diligent::RefCntAutoPtr<Diligent::IShaderSourceInputStreamFactory> pShaderSourceFactory;
		pEngineFactory->CreateDefaultShaderSourceStreamFactory(searchDirectories, &pShaderSourceFactory);

		Diligent::ShaderCreateInfo ShaderCI;
		ShaderCI.SourceLanguage = Diligent::SHADER_SOURCE_LANGUAGE_HLSL;

		ShaderCI.Desc.ShaderType = Diligent::SHADER_TYPE_VERTEX;
		ShaderCI.Desc.Name = vertexFilename;
		ShaderCI.FilePath = vertexFilename;
		ShaderCI.pShaderSourceStreamFactory = pShaderSourceFactory;
		m_pDevice->CreateShader(ShaderCI, &m_pVS);

		ShaderCI.Desc.ShaderType = Diligent::SHADER_TYPE_PIXEL;
		ShaderCI.Desc.Name = pixelFilename;
		ShaderCI.FilePath = pixelFilename;
		ShaderCI.pShaderSourceStreamFactory = pShaderSourceFactory;
		m_pDevice->CreateShader(ShaderCI, &m_pPS);

		return true;
	}

	bool createPipelineStateObject(const Diligent::Char* psoName, const bool flipHandedness = false) {
		Diligent::GraphicsPipelineStateCreateInfo PSOCreateInfo;
		PSOCreateInfo.PSODesc.Name = psoName;
		PSOCreateInfo.PSODesc.PipelineType = Diligent::PIPELINE_TYPE_GRAPHICS;
		
		Diligent::GraphicsPipelineDesc& GraphicsPipeline = PSOCreateInfo.GraphicsPipeline;
		GraphicsPipeline.NumRenderTargets = 1;
		GraphicsPipeline.RTVFormats[0] = m_pSwapChain->GetDesc().ColorBufferFormat;
		GraphicsPipeline.DSVFormat = m_pSwapChain->GetDesc().DepthBufferFormat;
		GraphicsPipeline.PrimitiveTopology = Diligent::PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
		GraphicsPipeline.DepthStencilDesc.DepthEnable = true;
		GraphicsPipeline.RasterizerDesc.FrontCounterClockwise = flipHandedness;

		Diligent::LayoutElement LayoutElems[] = {
			Diligent::LayoutElement{0, 0, 3, Diligent::VT_FLOAT32, Diligent::False}, //ATTRIB0 - Pos
		};
		GraphicsPipeline.InputLayout.LayoutElements = LayoutElems;
		GraphicsPipeline.InputLayout.NumElements = _countof(LayoutElems);

		PSOCreateInfo.pVS = m_pVS;
		PSOCreateInfo.pPS = m_pPS;

		Diligent::ShaderResourceVariableDesc Vars[] = {
			{Diligent::SHADER_TYPE_VERTEX, "Constants", Diligent::SHADER_RESOURCE_VARIABLE_TYPE_STATIC}
		};
		PSOCreateInfo.PSODesc.ResourceLayout.Variables = Vars;
		PSOCreateInfo.PSODesc.ResourceLayout.NumVariables = _countof(Vars);

		m_pDevice->CreateGraphicsPipelineState(PSOCreateInfo, &m_pPSO);
		return true;
	}

	bool createVsConstants(const Diligent::Char* constantsName) {
		Diligent::BufferDesc CBDesc;
		CBDesc.Name = constantsName;
		CBDesc.Size = sizeof(Constants);
		CBDesc.Usage = Diligent::USAGE_DYNAMIC;
		CBDesc.BindFlags = Diligent::BIND_UNIFORM_BUFFER;
		CBDesc.CPUAccessFlags = Diligent::CPU_ACCESS_WRITE;
		m_pDevice->CreateBuffer(CBDesc, nullptr, &m_pVSConstants);
		m_pPSO->GetStaticVariableByName(Diligent::SHADER_TYPE_VERTEX, "Constants")->Set(m_pVSConstants);
		m_pPSO->CreateShaderResourceBinding(&m_pSRB, true);

		return true;
	}

	void CreatePipelineAndGeometry() {
		if (!m_shadersInitialized) {
			const Diligent::Char* vertexFilename = "test.vsh";
			const Diligent::Char* pixelFilename = "test.psh";
			m_shadersInitialized = createShaders(vertexFilename, pixelFilename);
		}
		
		if (!m_psoInitialized) {
			const Diligent::Char* psoName = "Test";
			const Diligent::Char* flippedPsoName = "Flipped Test";
			//m_psoInitialized = createPipelineStateObject(psoName);
			m_psoInitialized = createPipelineStateObject(flippedPsoName, true);
		}
		
		if (!m_vsConstantsInitialized) {
			const Diligent::Char* constantsName = "worldViewProj";
			m_vsConstantsInitialized = createVsConstants(constantsName);
		}
		
		Vertex CubeVertices[] = {
			{ -1,-1,-1 },
			{ -1, 1,-1 },
			{  1, 1,-1 },
			{  1,-1,-1 },
			{ -1,-1, 1 },
			{ -1, 1, 1 },
			{  1, 1, 1 },
			{  1,-1, 1 },
		};

		if (coords.size() > 1) {
			Diligent::BufferDesc VertBuffDesc;
			VertBuffDesc.Name = "Cube Vertex Buffer";
			VertBuffDesc.Usage = Diligent::USAGE_DEFAULT;
			VertBuffDesc.BindFlags = Diligent::BIND_VERTEX_BUFFER;
			Diligent::BufferData VBData;
			VertBuffDesc.Size = coords.size() * sizeof(float);
			VBData.pData = coords.data();
			VBData.DataSize = coords.size() * sizeof(float);
			m_pCubeVertexBuffer.Release();
			m_pDevice->CreateBuffer(VertBuffDesc, &VBData, &m_pCubeVertexBuffer);
		} else {
			Diligent::BufferDesc VertBuffDesc;
			VertBuffDesc.Name = "Cube Vertex Buffer";
			VertBuffDesc.Usage = Diligent::USAGE_DEFAULT;
			VertBuffDesc.BindFlags = Diligent::BIND_VERTEX_BUFFER;
			Diligent::BufferData VBData;
			VertBuffDesc.Size = sizeof(CubeVertices);
			VBData.pData = CubeVertices;
			VBData.DataSize = sizeof(CubeVertices);
			m_pDevice->CreateBuffer(VertBuffDesc, &VBData, &m_pCubeVertexBuffer);
		}

		unsigned int Indices[] = {
			2,0,1, 2,3,0,
			4,6,5, 4,7,6,
			0,7,4, 0,3,7,
			1,5,6, 1,6,2,
			0,4,5, 0,5,1,
			3,6,7, 3,2,6
		};

		if (tris.size() > 1) {
			Diligent::BufferDesc IndBuffDesc;
			IndBuffDesc.Name = "Cube Index Buffer";
			IndBuffDesc.Usage = Diligent::USAGE_DEFAULT;
			IndBuffDesc.BindFlags = Diligent::BIND_INDEX_BUFFER;
			Diligent::BufferData IBData;
			IndBuffDesc.Size = tris.size() * sizeof(unsigned int);
			IBData.pData = tris.data();
			IBData.DataSize = tris.size() * sizeof(unsigned int);
			m_pCubeIndexBuffer.Release();
			m_pDevice->CreateBuffer(IndBuffDesc, &IBData, &m_pCubeIndexBuffer);
		} else {
			Diligent::BufferDesc IndBuffDesc;
			IndBuffDesc.Name = "Cube Index Buffer";
			IndBuffDesc.Usage = Diligent::USAGE_DEFAULT;
			IndBuffDesc.BindFlags = Diligent::BIND_INDEX_BUFFER;
			Diligent::BufferData IBData;
			IndBuffDesc.Size = sizeof(Indices);
			IBData.pData = Indices;
			IBData.DataSize = sizeof(Indices);
			m_pDevice->CreateBuffer(IndBuffDesc, &IBData, &m_pCubeIndexBuffer);
		}
	}

	void OnSize(wxSizeEvent& event) {
		const wxSize size = event.GetSize();
		if (m_pSwapChain && size.x > 0 && size.y > 0) {
			//Update backbuffer resolution to native window dimensions
			m_pSwapChain->Resize(static_cast<uint32_t>(size.x), static_cast<uint32_t>(size.y));
		}
		event.Skip();
	}

	enum UnicodeKeyCodes : int {
		A = 65,
		D = 68,
		S = 83,
		W = 87
	};

	void OnKeyPress(wxKeyEvent& event) {
		int keyCode = event.GetUnicodeKey();
		if (keyCode == UnicodeKeyCodes::A) {
			RotOptimizeParams params;
			//or .supportObjectElevation(0.0f) / .padAroundObject(true)
			params.accuracy(1.0f).onFloor(false);
			Diligent::double2 rot = findLeastSupportsRotation({coords, tris}, params);

			// Build the rotation matrix in Diligent Engine (row-major, row-vector v * M):
			m_rotMat = float4x4::RotationX(static_cast<float>(rot.x)) * float4x4::RotationY(static_cast<float>(rot.y));
			float3 prevBBoxCenter = boundingBoxCenter({ coords, tris });
			float3 newBBoxCenter = boundingBoxCenter({ coords, tris }, m_rotMat);
			m_posMat = float4x4::Translation(prevBBoxCenter - newBBoxCenter);
			wxLogDebug("Found best rotation of " + std::to_string(rot.x) + "X and " + std::to_string(rot.y) + "Y");
		}
		if (keyCode == UnicodeKeyCodes::S) {
			TriangleMesh mesh(coords, tris);
			mesh = transformMesh(mesh, m_posMat * m_rotMat);
			WriterProvider provider(mesh.vertices, mesh.indices);
			microstl::Writer::writeStlFile("dump.stl", provider);
		}
		//wxLogDebug(std::to_string(keyCode));
	}

	void OnMouseWheel(wxMouseEvent& event) {
		int rotation = event.GetWheelRotation();
		m_wheelRotation += rotation / 200.f;
		if (m_wheelRotation > 3.f) m_wheelRotation = 3.f;
		else if (m_wheelRotation < -20.f) m_wheelRotation = -20.f;
		m_fov = atanf(m_wheelRotation - Diligent::PI_F / 4.f) / 2.f + Diligent::PI_F / 4.f;
		//wxLogDebug(std::to_string(m_fov) + " " + std::to_string(m_wheelRotation));
	}

	void OnMouseLeftDown(wxMouseEvent& event) {
		m_lastMouseCoordsLeftX = event.GetX();
		m_lastMouseCoordsLeftY = event.GetY();
	}

	void OnMouseRightDown(wxMouseEvent& event) {
		m_lastMouseCoordsRightX = event.GetX();
		m_lastMouseCoordsRightY = event.GetY();
	}

	float3 getEyePosition() {
		return {
			m_target.x + m_radius * cosf(m_pitch) * sinf(m_yaw),
			m_target.y + m_radius * cosf(m_pitch) * cosf(m_yaw),
			m_target.z + m_radius * sinf(m_pitch)
		};
	}

	void updateViewRotation(wxCoord mouseCoordsX, wxCoord mouseCoordsY) {
		wxSize windowSize = this->GetSize();
		//Full screen drag rotates roughly 1 full revolution (2*PI)
		float sensitivity = (2.f * Diligent::PI_F) / static_cast<float>(windowSize.x);

		m_yaw += (m_lastMouseCoordsLeftX - mouseCoordsX) * sensitivity;
		m_pitch += (mouseCoordsY - m_lastMouseCoordsLeftY) * sensitivity;

		//Clamp pitch to avoid gimbal singularity (+/- 89 degrees)
		m_pitch = std::clamp(m_pitch, -m_pitchMax, m_pitchMax);

		float3 eye = getEyePosition();
		float3 worldUp = { 0.f, 0.f, 1.f };
		m_view = createLookAtLH(eye, m_target, worldUp) * float4x4::Translation(m_viewTranslation);

		m_lastMouseCoordsLeftX = mouseCoordsX;
		m_lastMouseCoordsLeftY = mouseCoordsY;

		//wxLogDebug(std::to_string(m_yaw) + " " + std::to_string(m_pitch));
	}

	void OnMouseMove(wxMouseEvent& event) {
		if (event.RightIsDown()) {
			wxCoord mouseCoordsX = event.GetX();
			wxCoord mouseCoordsY = event.GetY();
			wxSize windowSize = this->GetSize();
			float aspectRatio = static_cast<float>(windowSize.y) / static_cast<float>(windowSize.x);
			float translateX = 40.f * (mouseCoordsX - m_lastMouseCoordsRightX) / windowSize.x;
			float translateY = aspectRatio * 40.f * (m_lastMouseCoordsRightY - mouseCoordsY) / windowSize.y;
			m_viewTranslation += float3(translateX, translateY, 0.f);
			m_view *= float4x4::Translation(translateX, translateY, 0.f);
			m_lastMouseCoordsRightX = mouseCoordsX;
			m_lastMouseCoordsRightY = mouseCoordsY;
		}

		if (event.LeftIsDown()) {
			updateViewRotation(event.GetX(), event.GetY());
		}

		//wxLogDebug(std::to_string(mouseCoordsX) + " " + std::to_string(mouseCoordsX));
	}

	void OnFileDrop(wxDropFilesEvent& event) {
		const wxString* filenames = event.GetFiles();
		size_t filesCount = event.GetNumberOfFiles();
		for (int i = 0; i < event.GetNumberOfFiles(); i++) {
			wxLogDebug(filenames[i]);
			try {
#ifndef USE_STL_READER
				StlReaderHandlerLhToRh handler(true);
				microstl::Result result = microstl::Reader::readStlFile(filenames[i].wc_str(), handler);
				handler.populate(coords, tris);
#else
				stl_reader::ReadStlFile(filenames[i], coords, normals, tris, solids);
#endif
				centerBoundingBox(coords);
				CreatePipelineAndGeometry();
				wxLogDebug("Loaded successfully");
			} catch (std::exception& e) {
				wxLogDebug(e.what());
			}
		}
	}

	void OnPaint(wxPaintEvent&) {
		//Necessary to validate update region in wxWidgets
		wxPaintDC dc(this);

		if (!m_pSwapChain) return;

		auto* pRTV = m_pSwapChain->GetCurrentBackBufferRTV();
		auto* pDSV = m_pSwapChain->GetDepthBufferDSV();

		//1. Clear framebuffers
		const float ClearColor[] = { 0.f, 0.f, 0.f, 1.f };
		m_pImmediateContext->SetRenderTargets(1, &pRTV, pDSV, Diligent::RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
		m_pImmediateContext->ClearRenderTarget(pRTV, ClearColor, Diligent::RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
		m_pImmediateContext->ClearDepthStencil(pDSV, Diligent::CLEAR_DEPTH_FLAG, 1.0f, 0, Diligent::RESOURCE_STATE_TRANSITION_MODE_TRANSITION);

		//2. Compute transform matrices
		const auto& SCDesc = m_pSwapChain->GetDesc();
		float AspectRatio = static_cast<float>(SCDesc.Width) / static_cast<float>(SCDesc.Height);

		float4x4 Proj = float4x4::Projection(m_fov, AspectRatio, 0.1f, 100.0f, false);
		float4x4 Model = m_posMat * m_rotMat * float4x4::Scale({ -1, 1, 1 });

		//3. Update uniform buffer
		{
			Diligent::MapHelper<Constants> CBConstants(m_pImmediateContext, m_pVSConstants, Diligent::MAP_WRITE, Diligent::MAP_FLAG_DISCARD);
			CBConstants->WorldView = (Model * m_view).Transpose();
			CBConstants->Proj = Proj.Transpose();
			CBConstants->ReversedWindingOrder = determineHandednessChange(Model);
		}

		//4. Bind pipeline & geometry
		const uint64_t offset = 0;
		Diligent::IBuffer* pBuffs[] = { m_pCubeVertexBuffer };
		m_pImmediateContext->SetVertexBuffers(0, 1, pBuffs, &offset, Diligent::RESOURCE_STATE_TRANSITION_MODE_TRANSITION, Diligent::SET_VERTEX_BUFFERS_FLAG_RESET);
		m_pImmediateContext->SetIndexBuffer(m_pCubeIndexBuffer, 0, Diligent::RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
		m_pImmediateContext->SetPipelineState(m_pPSO);
		m_pImmediateContext->CommitShaderResources(m_pSRB, Diligent::RESOURCE_STATE_TRANSITION_MODE_TRANSITION);

		// 5. Draw call
		Diligent::DrawIndexedAttribs DrawAttrs;
		DrawAttrs.IndexType = Diligent::VT_UINT32;
		DrawAttrs.NumIndices = tris.size() > 1 ? tris.size() : 36;
		DrawAttrs.Flags = Diligent::DRAW_FLAG_VERIFY_ALL;
		m_pImmediateContext->DrawIndexed(DrawAttrs);

		// 6. Present to viewport (synchronized with VSync)
		m_pSwapChain->Present(1);
	}
};
