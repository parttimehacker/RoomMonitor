from django.urls import path

from . import views

urlpatterns = [
    path("", views.home, name="home"),
    path("rooms/<int:pk>/", views.room, name="room"),
    path("rooms/<int:pk>/history.json", views.history, name="history"),
]
