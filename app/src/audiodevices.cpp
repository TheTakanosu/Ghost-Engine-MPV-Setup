#include "audiodevices.h"

#include <QSettings>

#include <windows.h>
#include <mmdeviceapi.h>
#include <functiondiscoverykeys_devpkey.h>
#include <propvarutil.h>

namespace audiodevices {

namespace {

template <typename T>
struct Releaser {
    T *p = nullptr;
    ~Releaser() { if (p) p->Release(); }
};

} // namespace

QVector<Device> list()
{
    QVector<Device> out;
    const HRESULT init = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    {
        Releaser<IMMDeviceEnumerator> enumerator;
        if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, __uuidof(IMMDeviceEnumerator),
                                    reinterpret_cast<void **>(&enumerator.p)))) {
            if (SUCCEEDED(init))
                CoUninitialize();
            return out;
        }
        QString defaultId;
        {
            Releaser<IMMDevice> def;
            LPWSTR id = nullptr;
            if (SUCCEEDED(enumerator.p->GetDefaultAudioEndpoint(eRender, eConsole, &def.p)) && SUCCEEDED(def.p->GetId(&id))) {
                defaultId = QString::fromWCharArray(id);
                CoTaskMemFree(id);
            }
        }
        Releaser<IMMDeviceCollection> devices;
        UINT count = 0;
        if (SUCCEEDED(enumerator.p->EnumAudioEndpoints(eRender, DEVICE_STATE_ACTIVE, &devices.p)) &&
            SUCCEEDED(devices.p->GetCount(&count))) {
            for (UINT i = 0; i < count; ++i) {
                Releaser<IMMDevice> device;
                if (FAILED(devices.p->Item(i, &device.p)))
                    continue;
                LPWSTR id = nullptr;
                if (FAILED(device.p->GetId(&id)))
                    continue;
                const QString endpoint = QString::fromWCharArray(id);
                CoTaskMemFree(id);
                QString label = endpoint;
                Releaser<IPropertyStore> store;
                if (SUCCEEDED(device.p->OpenPropertyStore(STGM_READ, &store.p))) {
                    PROPVARIANT name;
                    PropVariantInit(&name);
                    if (SUCCEEDED(store.p->GetValue(PKEY_Device_FriendlyName, &name)) && name.vt == VT_LPWSTR)
                        label = QString::fromWCharArray(name.pwszVal);
                    PropVariantClear(&name);
                }
                const Device d{QStringLiteral("wasapi/") + endpoint, label};
                if (endpoint == defaultId)
                    out.prepend(d);
                else
                    out << d;
            }
        }
    }
    if (SUCCEEDED(init))
        CoUninitialize();
    return out;
}

QString chosen()
{
    const QString wanted = QSettings().value("playback/audioDevice").toString();
    if (wanted.isEmpty())
        return {};
    for (const Device &d : list())
        if (d.mpvName == wanted)
            return wanted;
    return {};
}

} // namespace audiodevices
